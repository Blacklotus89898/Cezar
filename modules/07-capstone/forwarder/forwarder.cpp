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
    // TODO: launch one std::thread per worker running worker_loop(*worker).
    started_ = true;
}

std::size_t Forwarder::submit(const Packet &p)
{
    // TODO: parse to get the 5-tuple, pick worker = flow_hash % workers (unparseable → 0),
    //       push into that worker's ring, retrying (with yield) while it's full.
    (void)p;
    return 0;
}

void Forwarder::worker_loop(Worker &w)
{
    // TODO: pop + process until stopping_ is set AND the ring is empty.
    //       Race to think about: stop() may be called right after the producer's last push.
    (void)w;
}

void Forwarder::process(Worker &w, Packet &p)
{
    // TODO: count rx; parse (drop_parse); rt_lookup on dst_ip (drop_no_route, also if
    //       nexthop >= n_nexthops_); ipv4_decrement_ttl on the IP header (drop_ttl);
    //       then count forwarded + per_nexthop and append a Forwarded record to w.out.
    //       Use bump() for counters — why is that OK here but not in general?
    (void)w;
    (void)p;
    (void)bump;
}

void Forwarder::stop()
{
    // TODO: set stopping_, join every worker. Must be safe to call twice and if start() never ran.
    stopped_ = true;
}

Telemetry Forwarder::snapshot() const
{
    Telemetry t;
    // TODO: sum every worker's counters.
    t.per_nexthop.assign(n_nexthops_, 0);
    t.per_worker_rx.assign(workers_.size(), 0);
    return t;
}
