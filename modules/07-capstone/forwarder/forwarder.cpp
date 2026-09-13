#include "forwarder.hpp"

std::uint32_t flow_hash(const pkt_info &p)
{
    // Murmur3-style mixing of the 5-tuple.
    std::uint64_t h = (static_cast<std::uint64_t>(p.src_ip) << 32) | p.dst_ip;
    h ^= (static_cast<std::uint64_t>(p.src_port) << 24) ^ (static_cast<std::uint64_t>(p.dst_port) << 8) ^ p.protocol;
    h ^= h >> 33;
    h *= 0xff51afd7ed558ccdULL;
    h ^= h >> 33;
    h *= 0xc4ceb9fe1a85ec53ULL;
    h ^= h >> 33;
    return static_cast<std::uint32_t>(h);
}

// Single-writer increment: no LOCK prefix, still a well-defined read for snapshot().
static inline void bump(std::atomic<std::uint64_t> &c, std::uint64_t by = 1)
{
    c.store(c.load(std::memory_order_relaxed) + by, std::memory_order_relaxed);
}

Forwarder::Forwarder(std::size_t n_workers, const rt *table, std::size_t n_nexthops)
    : table_(table), n_nexthops_(n_nexthops)
{
    if (n_workers == 0)
        n_workers = 1;
    for (std::size_t i = 0; i < n_workers; i++)
        workers_.push_back(std::make_unique<Worker>(n_nexthops)); // rings are big: heap, stable address
}

Forwarder::~Forwarder()
{
    stop();
}

void Forwarder::start()
{
    if (started_)
        return;
    started_ = true;
    for (auto &w : workers_) {
        Worker *wp = w.get();
        w->thread = std::thread([this, wp] { worker_loop(*wp); });
    }
}

std::size_t Forwarder::submit(const Packet &p)
{
    pkt_info info;
    std::size_t idx = 0;
    if (parse_packet(p.data, p.len, &info) == PKT_OK)
        idx = flow_hash(info) % workers_.size(); // a NIC does this in hardware (RSS)
    Worker &w = *workers_[idx];
    for (int spins = 0; !w.ring.try_push(p); spins++) {
        if (spins > 64)
            std::this_thread::yield(); // backpressure: wait for the worker to drain
    }
    return idx;
}

void Forwarder::worker_loop(Worker &w)
{
    Packet p;
    int idle = 0;
    for (;;) {
        if (w.ring.try_pop(p)) {
            idle = 0;
            process(w, p);
            continue;
        }
        // Check the stop flag only when the ring is empty, and re-check the ring after
        // seeing it: a packet may have been pushed between our try_pop and the load.
        if (stopping_.load(std::memory_order_acquire)) {
            if (!w.ring.try_pop(p))
                return;
            process(w, p);
            continue;
        }
        if (++idle > 128)
            std::this_thread::yield(); // real dataplanes busy-poll a dedicated core instead
    }
}

void Forwarder::process(Worker &w, Packet &p)
{
    bump(w.rx);
    pkt_info info;
    if (parse_packet(p.data, p.len, &info) != PKT_OK) {
        bump(w.drop_parse);
        return;
    }
    std::uint32_t nh;
    if (!rt_lookup(table_, info.dst_ip, &nh, nullptr) || nh >= n_nexthops_) {
        bump(w.drop_no_route);
        return;
    }
    // info.l3 points into p.data (which we own): safe to modify in place.
    if (ipv4_decrement_ttl(const_cast<std::uint8_t *>(info.l3)) != 0) {
        bump(w.drop_ttl); // real router: generate ICMP Time Exceeded
        return;
    }
    bump(w.forwarded);
    bump(w.per_nexthop[nh]);
    w.out.push_back(Forwarded{p.seq, flow_hash(info), nh, info.l3[8]});
}

void Forwarder::stop()
{
    if (stopped_)
        return;
    stopped_ = true;
    stopping_.store(true, std::memory_order_release);
    for (auto &w : workers_)
        if (w->thread.joinable())
            w->thread.join();
}

Telemetry Forwarder::snapshot() const
{
    Telemetry t;
    t.per_nexthop.assign(n_nexthops_, 0);
    for (const auto &w : workers_) {
        std::uint64_t rx = w->rx.load(std::memory_order_relaxed);
        t.rx += rx;
        t.per_worker_rx.push_back(rx);
        t.forwarded += w->forwarded.load(std::memory_order_relaxed);
        t.drop_parse += w->drop_parse.load(std::memory_order_relaxed);
        t.drop_no_route += w->drop_no_route.load(std::memory_order_relaxed);
        t.drop_ttl += w->drop_ttl.load(std::memory_order_relaxed);
        for (std::size_t i = 0; i < n_nexthops_; i++)
            t.per_nexthop[i] += w->per_nexthop[i].load(std::memory_order_relaxed);
    }
    return t;
}
