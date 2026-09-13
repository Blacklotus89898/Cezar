# telemetryd: a multithreaded telemetry server in C++

A small, complete server: many TCP clients stream metric samples, one epoll I/O thread parses
them, a bounded queue hands them to a worker pool, workers aggregate into a sharded metrics
store, and clients can query the results. It has graceful shutdown, logging, CMake presets
for sanitizers, Valgrind, and a benchmark.

```
             TCP clients
            /     |     \
           ▼      ▼      ▼
  ┌────────────────────────────────┐
  │ I/O thread (epoll, non-blocking)│  accept · read · split lines · parse · reply
  └───────────────┬────────────────┘
                  │ push (blocks when full → TCP backpressure)
          ┌───────▼────────┐
          │  BoundedQueue  │  mutex + 2 condition variables + close()
          └──┬─────┬─────┬─┘
             ▼     ▼     ▼
          Worker Worker Worker     thread pool
             └─────┼─────┘
          ┌────────▼───────┐
          │  MetricsStore  │  16 shards × (mutex + hash map)
          └────────────────┘
```

**What it lets you talk about in an interview:** C++17 (RAII, move semantics, `std::thread`,
`std::optional`), Linux (epoll, eventfd, non-blocking sockets, signals via `sigwait`), TCP
(byte streams and framing, partial writes, backpressure, SIGPIPE), concurrency (bounded
queue, condition variables, thread pool, lock sharding), memory (buffers, ownership with
`unique_ptr`), debugging (GDB, ASan, TSan, Valgrind) and performance (benchmark, scaling
analysis).

## Protocol (line-based, try it with `nc`)

| Send | Reply |
|---|---|
| `cpu.load 0.73` | nothing: the sample is queued |
| `PING` | `PONG` |
| `STATS` | `metric cpu.load count=1 sum=0.73 min=0.73 max=0.73 mean=0.73` … `END` |
| `SERVER` | `connections=3 active=1 received=120 processed=120 errors=0 queue=0` |
| `QUIT` | `BYE`, then close |
| anything invalid | `ERR <reason>` |

## Build and run (WSL Ubuntu: cmake 3.22, gcc 11)

```bash
cd /mnt/c/Users/songy/Cezar/projects/telemetryd
cmake --preset debug && cmake --build --preset debug -j
ctest --preset debug                       # unit + in-process server tests

build/debug/telemetryd --port 9000 --workers 4 --log-level debug
# another terminal:
printf 'cpu 1\ncpu 3\nmem 42\nSTATS\nSERVER\nQUIT\n' | nc 127.0.0.1 9000
# Ctrl+C the server: watch the graceful shutdown in the log
```

## Your work

Stubs with `TODO`s (tests fail until they're done). Suggested order:

| Step | File | Tests | Concepts |
|---|---|---|---|
| 1 | `src/protocol.cpp` `parse_line` | `ctest --preset debug -R protocol` | strict parsing, `string_view`, `strtod` |
| 2 | `src/bounded_queue.hpp` | `-R bounded_queue` | mutex, condition variables, close semantics |
| 3 | `src/metrics.cpp` | `-R metrics` | lock sharding, thread-safe aggregation |
| 4 | `src/server.cpp` `worker_loop` | | thread pool, draining on shutdown |
| 5 | `src/server.cpp` `accept_clients`, `close_conn` | `-R server` | non-blocking accept, epoll registration |
| 6 | `src/server.cpp` `on_readable`, `flush`, `handle_line` | | edge-triggered reads, line framing, partial writes |
| 7 | `src/server.cpp` `io_loop` | all | event loop, graceful shutdown ordering |

Provided (read them, they're part of the design): `start()`/`stop()` lifecycle, `log.cpp`,
`main.cpp` (sigwait signal handling), `tools/bench.cpp`.

Compare with the reference after you pass: `git diff main solutions -- projects/telemetryd/src/`.

**Background:** course [Lesson 03](../../docs/lessons/03-concurrency.md) (queues, condvars, thread pools)
and [Lesson 05](../../docs/lessons/05-networking.md) §9–10 (sockets, epoll). Exercises
`03-concurrency/ex01_bounded_queue`, `ex02_thread_pool` and `05-networking/ex04_epoll_server`
are the smaller versions of steps 2, 4 and 5–7.

## Verify like a professional

```bash
# AddressSanitizer + UBSan: memory errors, leaks, UB
cmake --preset asan && cmake --build --preset asan -j && ctest --preset asan

# ThreadSanitizer: data races and lock-order inversions
cmake --preset tsan && cmake --build --preset tsan -j && ctest --preset tsan

# Valgrind memcheck on the debug build (no recompile needed, slower)
cmake --build --preset debug --target valgrind
```

## Debug with GDB

```bash
gdb -q --args build/debug/telemetryd --port 9000 --workers 2
(gdb) break Server::handle_line
(gdb) run
# in another terminal: echo PING | nc 127.0.0.1 9000
(gdb) bt                         # io_loop → on_readable → handle_line
(gdb) p line                     # the string_view being parsed
(gdb) info threads               # 1 main (sigwait) + 1 I/O + 2 workers
(gdb) thread apply all bt        # what every thread is doing (workers in pop() → condvar wait)
```
Deliberately break something and find it:
- Remove `queue_.close()` from `io_loop`. Ctrl+C now hangs. Attach with `gdb -p $(pgrep telemetryd)` and run `thread apply all bt`: the workers are stuck in `pthread_cond_wait` inside `pop()`, and main is stuck in `join()`.
- Hold `lifecycle_mu_` while calling `stats()` from a lock-taking path and watch TSan report the lock-order problem.
- Use a `std::string_view` into `c.in` **after** erasing from `c.in`, and watch ASan report `heap-use-after-free`.

## Benchmark

```bash
scripts/bench.sh                     # parsing/queue/lock overhead dominates
DELAY_US=50 scripts/bench.sh         # 50 µs "real work" per sample → worker count matters
```
The output reports send throughput, end-to-end throughput (processed/s), and PING latency p50/p99 under load.

Reference numbers from this machine (12 CPUs, WSL2, 4 clients) so you know what to expect:

| Run | workers=1 | workers=4 |
|---|---|---|
| `DELAY_US=0`, 200k samples | ~3.3 M samples/s end-to-end | **~0.07 M samples/s** (slower!) with PING p50 in the hundreds of ms |
| `DELAY_US=50`, 20k samples | ~8.5 k samples/s | ~34 k samples/s (≈4×) |

Yes: with trivial work, **more workers made it ~45× slower**. Explaining that is the best
interview story this project gives you.

Questions to answer with your numbers (write them in this README):
1. With `DELAY_US=0`, why is 4 workers *slower* than 1? (Hints: when workers are faster than the producer the queue is usually empty, so every `push` wakes a sleeping worker, which means a futex syscall plus a context switch per sample; the workers then contend on one queue mutex; `pidstat -w 1` shows context switches exploding. Once the queue fills, the I/O thread blocks in `push`, which is why PING latency explodes. Fixes: batch-pop many items per lock, only notify on the empty→non-empty transition, spin briefly before sleeping, or per-worker SPSC queues.)
2. With `DELAY_US=50`, how close to linear is the scaling up to your core count, and past it?
3. What happens to PING latency when the queue is full? Why? (The I/O thread is blocked in `push`, so replies to every client stall. How would you fix it? Per-connection pause via `EPOLLIN` re-arming, or a separate control connection/thread.)
4. What would you change first for 10× throughput? (Batch pops, per-worker SPSC queues with RSS-style hashing, an I/O thread per core with `SO_REUSEPORT`, avoid `std::string` allocations per sample.)

## Stretch goals
- Replace the shared queue with **per-worker SPSC rings** plus hash-by-metric dispatch (course 03/ex03 and capstone), then benchmark again.
- **Multiple I/O threads** with `SO_REUSEPORT`.
- Per-connection **backpressure** that doesn't block the whole I/O thread.
- A histogram per metric (p50/p99), or **HTTP `/metrics`** in Prometheus format.
- A **binary protocol** (length-prefixed) and a comparison of parse cost against text.
- Time-based **aggregation windows** (reset every 10 s) using `timerfd` in the event loop.
