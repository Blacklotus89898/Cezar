// Capstone — a miniature software forwarding plane (think: a tiny DPDK/VPP app).
//
//             submit()                      worker 0: parse → LPM → TTL/csum → counters
//   caller ──► RSS hash on 5-tuple ──► ring0 ─┘
//   (the "RX    │                    ► ring1 ── worker 1 ...
//    thread")   └──────────────────► ringN ── worker N
//
// Every piece is something you built:
//   parse_packet / ipv4_decrement_ttl  ← modules/05-networking/ex01_packet
//   rt_lookup                          ← modules/05-networking/ex02_lpm
//   SpscRing                           ← modules/03-concurrency/ex03_spsc_ring
// ...so finish those first.
//
// Design rules (and the reasons interviewers care about):
//   * RSS-style dispatch: hash the 5-tuple, pick a worker. All packets of a flow go
//     to ONE worker → per-flow ordering is preserved without any locks (TCP hates
//     reordering). Unparseable packets go to worker 0, which drops them.
//   * One SPSC ring per worker: the submitting thread is the only producer, the
//     worker the only consumer → lock-free, no contention.
//   * Per-worker statistics, each struct alignas(64) so workers never share a cache
//     line (false sharing). Single writer per counter → increment with
//     load+store(relaxed) instead of fetch_add (no LOCK-prefixed instruction).
//     snapshot() may read them from another thread at any time (atomics make that
//     well-defined; the totals are "eventually consistent" while running).
//   * The routing table is read-only while workers run (concurrent readers are
//     safe). Updating routes under traffic needs RCU or a generation swap — see the
//     module README's stretch goals.
//   * Backpressure: submit() never drops; if the target ring is full it spins/yields
//     until there's room.
//   * stop() is graceful: every submitted packet is processed before workers exit.
#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <thread>
#include <vector>

#include "../../03-concurrency/ex03_spsc_ring/spsc_ring.hpp"
extern "C" {
#include "../../05-networking/ex01_packet/packet.h"
#include "../../05-networking/ex02_lpm/lpm.h"
}

struct Packet {
    std::uint64_t seq = 0;  // submission order, for ordering checks
    std::uint16_t len = 0;
    std::uint8_t data[256] = {};
};

struct Forwarded {       // what a worker records for every forwarded packet
    std::uint64_t seq;
    std::uint32_t flow;  // flow hash
    std::uint32_t nexthop;
    std::uint8_t ttl_after;
};

struct Telemetry {
    std::uint64_t rx = 0, forwarded = 0, drop_parse = 0, drop_no_route = 0, drop_ttl = 0;
    std::vector<std::uint64_t> per_nexthop;  // index = nexthop id
    std::vector<std::uint64_t> per_worker_rx;
};

// 5-tuple hash (given). Same flow → same value.
std::uint32_t flow_hash(const pkt_info &p);

class Forwarder {
public:
    static constexpr std::size_t kRingSize = 1024;

    // table must outlive the Forwarder; nexthop ids in the table must be < n_nexthops.
    Forwarder(std::size_t n_workers, const rt *table, std::size_t n_nexthops);
    ~Forwarder();

    Forwarder(const Forwarder &) = delete;
    Forwarder &operator=(const Forwarder &) = delete;

    void start();

    // Called from ONE thread only (the single producer). Returns the worker index chosen.
    std::size_t submit(const Packet &p);

    // Process everything already submitted, then join workers. Idempotent.
    void stop();

    // Safe to call concurrently with running workers.
    Telemetry snapshot() const;

    // Forwarded records of one worker, in processing order. Only valid after stop().
    const std::vector<Forwarded> &output(std::size_t worker) const { return workers_[worker]->out; }

    std::size_t workers() const { return workers_.size(); }

private:
    struct alignas(kCacheLine) Worker {
        explicit Worker(std::size_t n_nexthops) : per_nexthop(n_nexthops) {}
        SpscRing<Packet, kRingSize> ring;
        std::thread thread;
        std::atomic<std::uint64_t> rx{0}, forwarded{0}, drop_parse{0}, drop_no_route{0}, drop_ttl{0};
        std::vector<std::atomic<std::uint64_t>> per_nexthop;
        std::vector<Forwarded> out;
    };

    void worker_loop(Worker &w);
    void process(Worker &w, Packet &p);

    const rt *table_;
    std::size_t n_nexthops_;
    std::vector<std::unique_ptr<Worker>> workers_;
    std::atomic<bool> stopping_{false};
    bool started_ = false, stopped_ = false;
};
