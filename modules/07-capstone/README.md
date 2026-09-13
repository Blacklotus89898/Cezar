# Module 07: Capstone forwarding plane

A multi-worker IPv4 forwarder built from your own parts:

| Part | From |
|---|---|
| `parse_packet`, `ipv4_decrement_ttl` | `05-networking/ex01_packet` |
| `rt_lookup` (longest-prefix match) | `05-networking/ex02_lpm` |
| `SpscRing` (lock-free queue) | `03-concurrency/ex03_spsc_ring` |

**Prerequisite:** those three exercises pass. The capstone links your implementations
(see `forwarder/DEPS`), so bugs there show up here.

```bash
make test EX=07-capstone
make MODE=tsan test EX=07-capstone      # must be clean
make MODE=release test EX=07-capstone   # look at the Mpps scaling report
```

Read the design comment at the top of `forwarder.hpp` before writing code. Then do
`start` → `submit` → `worker_loop` → `process` → `stop` → `snapshot`.

## Questions you should be able to answer after this

1. Why does RSS keep packets of one flow in order without locks? What breaks if a
   worker is added at runtime (the hash modulus changes)? How do NICs solve that
   (an indirection table)?
2. Why is `bump()` (load + store) correct here, when `x++` on a shared counter was a
   bug in the debugging lab? What would change if two threads could write the same counter?
3. `alignas(64)` on `Worker`: what happens to the scaling numbers without it? Try it.
4. Where does the producer spend time when a ring is full? What does a real NIC driver
   do instead (drop and count `rx_missed`, or apply flow control / PAUSE frames)?
5. Workers call `std::this_thread::yield()` when idle. DPDK busy-polls pinned cores at
   100% CPU. VPP and XDP take different approaches. What's the latency and power trade-off?
6. The routing table is read concurrently but never written. How would you add routes
   under traffic? (RCU / epoch-based reclamation / atomic pointer swap of a new table
   plus deferred free, or a seqlock for small structs.)

## Stretch goals

- Pin each worker to a core with `pthread_setaffinity_np` (module 04) and compare.
- Batch processing: pop up to 32 packets at once and process them in a tight loop
  (vector packet processing, as in VPP). Measure.
- Route updates under traffic: keep an `std::atomic<const rt*>`, build a new table,
  swap it in, and free the old one only after every worker has passed a quiescent point.
- Telemetry export: run the module 05 epoll server in another thread and answer
  `STATS` with a `snapshot()`. That's model-driven telemetry in miniature.
