# Lesson 07: Capstone architecture & system design

**Prepares you for:** `modules/07-capstone` and the "design a …" part of interviews
**JD lines:** *"high-performance routing and switching architectures, low-latency telemetry … drive system scalability"*, and preferred: *"high-throughput packet processing frameworks (e.g. DPDK, XDP)"*

The capstone ties Modules 03 and 05 into one system: a **multi-core software forwarding
plane**. Its architecture is DPDK/VPP's in miniature. After this lesson you should be able to
draw it on a whiteboard and defend every choice, which is exactly what a system-design round
for this role asks.

**Contents**
1. [What we're building](#1-what-were-building)
2. [The life of a packet](#2-the-life-of-a-packet)
3. [Design decision 1: RSS and flow affinity](#3-design-decision-1-rss-and-flow-affinity)
4. [Design decision 2: one SPSC ring per worker](#4-design-decision-2-one-spsc-ring-per-worker)
5. [Design decision 3: per-core statistics](#5-design-decision-3-per-core-statistics)
6. [Design decision 4: backpressure](#6-design-decision-4-backpressure)
7. [Design decision 5: graceful shutdown without races](#7-design-decision-5-graceful-shutdown-without-races)
8. [Mixing C and C++](#8-mixing-c-and-c)
9. [Measuring it](#9-measuring-it)
10. [Where real systems go further](#10-where-real-systems-go-further)
11. [System design interview template](#11-system-design-interview-template)
12. [Capstone game plan](#12-capstone-game-plan)

---

## 1. What we're building

```
                         ┌──── worker 0 (thread) ─────────────────────────────┐
                         │ ring0 → parse → LPM lookup → TTL/csum → counters     │
  submit(packet)         ├──── worker 1 ───────────────────────────────────────┤
  (the "RX thread") ─────►  ring1 → …                                          ├──► Forwarded records
  hash(5-tuple) % N      ├──── worker N-1 ─────────────────────────────────────┤     + telemetry snapshot()
                         │ ringN-1 → …                                          │
                         └──────────────────────────────────────────────────────┘
                              routing table (rt*): shared, READ-ONLY while running
```
The parts you already built:
| Component | Built in | Role here |
|---|---|---|
| `parse_packet`, `ipv4_decrement_ttl` | 05/ex01 | validate the packet, get the 5-tuple and destination, rewrite TTL + checksum |
| `rt_lookup` | 05/ex02 | choose the next hop |
| `SpscRing<Packet, 1024>` | 03/ex03 | the lock-free hand-off from dispatcher to worker |
| `std::thread`, `std::atomic` | 03 | workers and counters |

---

## 2. The life of a packet

```
 1. submit(p)                     [caller thread]
    parse_packet(p) → OK? → flow = flow_hash(5-tuple) → worker = flow % N     (unparseable → worker 0)
    while (!ring[worker].try_push(p)) yield();        ← backpressure: wait, never drop
 2. worker_loop                   [worker thread]
    try_pop(p) → process(p)
 3. process(p)
    rx++
    parse_packet  fails?          → drop_parse++        (e.g. corrupted header checksum)
    rt_lookup(dst) misses?        → drop_no_route++
    ipv4_decrement_ttl fails?     → drop_ttl++          (TTL was ≤ 1; a real router sends ICMP Time Exceeded)
    else forwarded++, per_nexthop[nh]++, record {seq, flow, nh, ttl_after}
 4. snapshot()                    [any thread, any time]
    sum every worker's counters
```

---

## 3. Design decision 1: RSS and flow affinity

**Receive Side Scaling (RSS):** the NIC hashes each packet's 5-tuple
`(src IP, dst IP, protocol, src port, dst port)` and picks an RX queue, and so a core.

Why hash **flows** instead of spraying packets round-robin?
```
 round-robin:   flow F packets 1,2,3 → workers 0,1,2 → finish in order 2,1,3 → REORDERED
 flow hash:     flow F → always worker 1 → one thread processes them in order → order preserved, no locks
```
- TCP treats reordering as loss (duplicate ACKs trigger fast retransmit), so throughput collapses.
- Per-flow state (NAT entries, counters, policers) lives on **one core**, so it needs no locks.
- **The downside:** a single heavy flow ("elephant") pins one core while others idle. Mitigations: better hash distribution, flowlet switching, or accepting it.
- **Changing the number of workers** changes `% N`, which remaps most flows (brief reordering). Real NICs use an **indirection table** (hash → bucket → queue), so rebalancing moves only some buckets. Consistent hashing is the same idea.

The capstone's tests check exactly this: each flow's packets appear on only one worker, with increasing sequence numbers.

---

## 4. Design decision 2: one SPSC ring per worker

```
  dispatcher ──► [ring 0] ──► worker 0          exactly ONE producer and ONE consumer per ring
             ──► [ring 1] ──► worker 1          → the SPSC ring's lock-free guarantees hold (Lesson 03 §7)
```
- **Why not one shared queue?** A shared MPMC queue needs a lock or CAS, and every worker contends on it. It doesn't scale.
- **Why not a mutex-protected deque per worker?** It works, but costs a lock per packet, which is millions of lock operations per second.
- **Rings hold packets by value** (fixed 272-byte buffers) for simplicity. Real systems pass **pointers** to buffers from a pool (DPDK: `rte_mbuf*` from `rte_mempool`), so moving a packet costs 8 bytes and the data never copies ("zero-copy").
- Ring size is a power of two (1024). That's large enough to absorb bursts, and small enough to stay in cache.

---

## 5. Design decision 3: per-core statistics

```cpp
struct alignas(64) Worker {                       // each worker's data starts on its own cache line
    std::atomic<uint64_t> rx, forwarded, drop_parse, ...;
    std::vector<std::atomic<uint64_t>> per_nexthop;
};
static inline void bump(std::atomic<uint64_t> &c) {
    c.store(c.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed);
}
```
Three ideas combine here:
1. **No shared counter.** Each worker has its own counters, so workers never write the same memory. There's no lock and no contention.
2. **`alignas(64)`** prevents false sharing between workers' counter blocks (Lesson 03 §8).
3. **`bump` = load + store instead of `fetch_add`.** Only ONE thread ever writes this counter, so there's no race between writers, and we skip the `LOCK`-prefixed atomic instruction. Why is it still `std::atomic`? Because `snapshot()` **reads** from another thread. Using `std::atomic` makes that concurrent read well-defined (no data race / UB), and the reader sees some recent value.

*Contrast with debugging-lab bug06:* there, **several threads wrote the same** `long`, so load+store loses updates. The difference is **the number of writers**.

`snapshot()` sums across workers. While traffic is flowing the totals are **approximately consistent** (rx may be read before forwarded is updated). For telemetry that's fine; exact consistency would cost locks in the hot path. This is how router interface counters work.

---

## 6. Design decision 4: backpressure

When a worker's ring is full, the dispatcher can:
| Policy | Effect | Used by |
|---|---|---|
| **block/retry** (capstone) | never drops; slows the producer; can stall other flows behind a slow worker (head-of-line blocking) | internal pipelines, tests |
| **drop + count** | bounded latency, loses packets, visible in a counter | NIC RX (`rx_missed_errors`), most dataplanes |
| **drop by priority / RED** | drop low-priority or random early packets before full | QoS on routers |
| **flow control** (PAUSE frames, PFC) | tells the upstream sender to pause | lossless Ethernet (RoCE, storage) |

A good interview answer names the trade-off: **lossless vs bounded latency**.

---

## 7. Design decision 5: graceful shutdown without races

Requirement: `stop()` must process **every** packet submitted before it, then join the workers.

The naive loop is broken:
```
 worker:    while (!stopping) { if (try_pop(p)) process(p); }        ← checks stop first
 producer:  push(last packet) ; stop()
 race:      worker sees ring empty → producer pushes last packet → producer sets stopping
            → worker checks stopping == true → exits → LAST PACKET NEVER PROCESSED
```
The correct loop checks the flag **only when the ring is empty**, and **re-checks the ring after seeing the flag**:
```
 loop:
   if try_pop(p): process(p); continue
   if stopping:
       if try_pop(p): process(p); continue     ← a packet may have arrived between the pop and the flag load
       else: exit                              ← now provably empty: all pushes happened before stop()
   yield / spin
```
Why the re-check is sufficient: the producer does **all** its pushes **before** setting `stopping`, on the same thread. So once the worker observes `stopping == true`, every push has already been published. An empty ring at that point really means done.

Also: `stop()` must be **idempotent**, and safe even if `start()` never ran (the destructor calls it).

---

## 8. Mixing C and C++

The parser and routing table are C; the forwarder is C++. Two things make that work:
```cpp
extern "C" {                                   // don't mangle these names: they're C functions
#include "../../05-networking/ex01_packet/packet.h"
#include "../../05-networking/ex02_lpm/lpm.h"
}
```
- C++ **mangles** function names (encoding parameter types for overloading): `parse_packet` becomes something like `_Z12parse_packet…`. The C object file exports plain `parse_packet`. Without `extern "C"`, you get a linker error: `undefined reference to parse_packet(...)`.
- Library headers usually do this themselves:
  ```c
  #ifdef __cplusplus
  extern "C" {
  #endif
  ...declarations...
  #ifdef __cplusplus
  }
  #endif
  ```
- `forwarder/DEPS` tells this repo's Makefile to compile `packet.c` and `lpm.c` **as C** and link them in.
- `const_cast<uint8_t*>(info.l3)` is needed because the parser exposes read-only pointers, but the worker **owns** that packet buffer and may modify it. The cast documents that decision.

---

## 9. Measuring it

```bash
make MODE=release test EX=07-capstone T=scaling     # prints Mpps for 1, 2, 4 workers
```
Experiments that make great interview stories:
1. **Scaling:** does 4 workers give ~4× the throughput of 1? Here, probably not, because the single dispatcher (which also parses) is the bottleneck. **Amdahl's law:** speedup ≤ 1 / (serial fraction). A real NIC does RSS in hardware, which removes that serial stage.
2. **Remove `alignas(64)`** from `Worker` and re-measure. Is false sharing visible?
3. **Replace `bump`** with `fetch_add`. Any difference? (Maybe small on x86; explain why it would matter more under contention.)
4. **Batching:** pop up to 32 packets per loop iteration before processing. Fewer atomic loads, warmer cache.
5. **Pinning:** pin each worker to a core (`pthread_setaffinity_np`) and compare the run-to-run variance.
6. **TSan run:** `make MODE=tsan test EX=07-capstone` must be clean. That's your proof the design is race-free.

Report numbers like an engineer: the configuration, the median of 5 runs, and what you changed.

---

## 10. Where real systems go further

| Topic | In the capstone | In production (VPP / DPDK / router NOS) |
|---|---|---|
| Packet I/O | `submit()` from a test | NIC poll-mode driver, hardware RSS queues, DMA |
| Buffers | copy 272 bytes into the ring | `rte_mbuf` pointers from hugepage pools; zero copy |
| Processing | one packet at a time | **vectors/batches** of 32–256 through a graph of nodes |
| Routing table | read-only while running | **live updates**: RCU or epoch-based reclamation, where readers never block (the Linux FIB uses RCU) |
| Lookup | binary trie | DIR-24-8 / Tree Bitmap in software; TCAM or algorithmic LPM in an ASIC |
| Next hop | an integer | adjacency: rewrite string (dst MAC, VLAN, MPLS labels), egress port, ECMP group |
| Idle workers | `yield()` | busy poll on isolated cores (DPDK), or adaptive interrupt/poll (NAPI, AF_XDP) |
| Telemetry | `snapshot()` | per-core counters exported via gNMI streaming telemetry, sampled flows (IPFIX/sFlow), INT |
| Control plane | none | BGP/IS-IS daemons compute routes → RIB → FIB download to the dataplane via shared memory / RPC |

**RCU route updates in one picture** (a stretch goal):
```
 readers: p = atomic_load(table_ptr); lookup(p, ...)            (no lock, no refcount)
 writer:  new = copy(old) + change; atomic_store(table_ptr, new)
          wait until every worker has passed a "quiescent point" (finished at least one loop iteration)
          free(old)                                            ← now no reader can still hold `old`
```

---

## 11. System design interview template

For "Design a packet forwarding path / telemetry pipeline / MAC learning service…":

1. **Clarify requirements (2–3 min):** throughput (Mpps/Gbps), latency (p99), packet sizes, number of flows/routes, lossless or best-effort, update rate of tables, hardware (cores, NIC features, ASIC?), failure behaviour.
2. **Back-of-envelope:** 10 GbE of 64-byte frames = **14.88 Mpps** → a 67 ns budget per packet on one core. That rules out syscalls, locks, allocation and cache misses per packet. 100 GbE is 148.8 Mpps, which forces multi-core or hardware.
3. **Draw the data path:** RX → classify/parse → lookup → rewrite → queue/schedule → TX. Name the thread and core boundaries and the queues between them.
4. **Scale-out:** RSS/flow affinity, per-core state, lock-free SPSC hand-offs, batching, NUMA locality, pinning.
5. **Data structures:** LPM choice and memory estimate; hash tables (load factor, deletion strategy); pools for buffers.
6. **Control ↔ data plane:** how tables get updated without stopping traffic (RCU/versioning), and how config and routing daemons feed it.
7. **Telemetry and debuggability:** per-core counters, drop reasons, sampling, tracing hooks, and how you'd debug a drop in production.
8. **Failure and overload:** backpressure vs drop policy, protecting the CPU/control plane (CoPP), watchdogs, graceful restart.
9. **Trade-offs:** say them explicitly (latency vs throughput, memory vs speed, determinism vs flexibility, software vs hardware offload).

Practise out loud with: *"Design the software forwarding path for a 4-core virtual router that must do 5 Mpps with <1 ms p99 latency, 1M routes, and route updates every second."*

<details><summary>Sketch answer</summary>

- 5 Mpps over 4 cores = 1.25 Mpps/core → ~800 ns per packet. That's feasible in user space with DPDK-style polling, but not with the kernel stack plus syscalls.
- NIC RSS into 4 queues, one pinned worker per core busy-polling its queue (no dispatcher thread), bursts of 32.
- Buffers from per-NUMA hugepage mempools, passed by pointer.
- Pipeline per worker: parse → validate → LPM (DIR-24-8: 1M routes fit, ~1–2 memory accesses; ~64 MB for the /24 table) → adjacency rewrite → TX queue.
- Route updates at 1/s: the control thread builds changes and applies them RCU-style (update the tbl24 entries atomically; defer freeing tbl8 groups until all workers pass a quiescent point).
- Per-core counters (cache-aligned), drop reasons, exported by a telemetry thread every second.
- Overload: drop at the RX queue and count (bounded latency beats lossless for a router). CoPP for packets punted to the control plane.
- Risks: elephant flows skew RSS (use a better hash key, or indirection-table rebalancing); cache misses in the LPM (hugepages, prefetch); p99 spikes from interrupts (isolate cores and move IRQs).
</details>

---

## 12. Capstone game plan

**Prerequisites:** `ex01_packet`, `ex02_lpm` and `ex03_spsc_ring` pass (the capstone links your code).

1. Read `forwarder.hpp` top to bottom. Note what's given: `flow_hash`, `bump`, the constructor/destructor, and the `Worker` struct.
2. `start()`: guard against a double start, and create one `std::thread` per worker capturing `this` and the worker pointer.
3. `submit()`: parse, choose the worker (§3), and `try_push` in a loop with `yield` after some spins.
4. `process()`: the §2 step 3 pipeline. Remember that `ipv4_decrement_ttl` needs the **IP header** pointer (`info.l3`), not the frame start.
5. `worker_loop()`: the §7 loop, **including the re-check**.
6. `stop()`: idempotent. Set the atomic flag, then join the joinable threads.
7. `snapshot()`: sum the counters into `Telemetry` (size `per_nexthop` to `n_nexthops_`, and push each worker's rx into `per_worker_rx`).
8. Run `make test EX=07-capstone`, then `MODE=tsan`, then `MODE=release`, and write down your scaling numbers.
9. Answer the six questions in `modules/07-capstone/README.md` out loud. You now have a real project story for the interview: *"I built a multi-core forwarding pipeline with RSS dispatch, lock-free rings and per-core telemetry, validated with ThreadSanitizer, and measured its scaling."*
