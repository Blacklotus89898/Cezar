# Schedule

> **A month or more, and want C++ to interview depth?** Use the 5-week plan in the
> [C++ mastery track](cpp/README.md#a-month-plus-schedule-about-23-focused-hours-on-weekdays-more-at-weekends),
> then come back to Lessons 04–07 below.

## Learn-first plan (recommended if you're rusty): 4 days

Read the lesson, do its warm-ups, *then* do that module's exercises. Around 10 focused hours a day.

| Day | Morning | Afternoon | Evening |
|---|---|---|---|
| 1 | [Lesson 01](lessons/01-c-memory.md) + warm-ups | Module 01 exercises | [Lesson 02](lessons/02-cpp-core.md) §1–5 + W1/W2 |
| 2 | Lesson 02 §6–12 + Module 02 exercises | [Lesson 03](lessons/03-concurrency.md) + warm-ups | Module 03 exercises |
| 3 | [Lesson 04](lessons/04-os-internals.md) + Module 04 exercises | [Lesson 05](lessons/05-networking.md) §1–7 + ex01–ex03 | Lesson 05 §8–12 + ex04 (epoll) |
| 4 | [Lesson 06](lessons/06-debugging.md) + debugging lab | [Lesson 07](lessons/07-capstone.md) + capstone | Mock interview: every lesson's interview questions, out loud |

**Have several extra days?** Build [`projects/telemetryd`](../projects/telemetryd/README.md) right after Module 03 + Lesson 05 §9–10. It turns queues, thread pools, epoll, sanitizers and benchmarking into one project you can talk about for an hour.

Only have the weekend? Do Days 1–2 on Saturday and Sunday. For Days 3–4, read the lessons, do
their warm-ups and interview questions, and leave the Module 04–07 exercises for weeknights.

---

# Weekend schedule (if your C/C++ is already fresh)

Paced for a **rusty / school-level** C/C++ baseline. Around 10 focused hours a day.
Honest framing: a weekend builds working fluency and interview talking points. Mastery
comes from the **redo passes** in the second table below. Do the exercises again from a
blank file a week later, without looking.

Working rhythm for every exercise (25–60 min each):

1. Read the header comment. It's the lesson. Answer its questions out loud.
2. `make test EX=<name>`: watch it fail.
3. Implement one function at a time. `make test EX=<name> T=<test>` to focus.
4. `make MODE=asan test EX=<name>` (plus `MODE=tsan` if threads are involved).
5. Only now: `git diff main solutions -- <exercise dir>`. Note anything you'd do differently.
6. Commit your work: `git commit -am "ex03 ringbuf done"`.

## Saturday: memory, C++, concurrency

| Time | Block | Exercises | Also read |
|---|---|---|---|
| 09:00–09:30 | Setup | `make list`, VS Code WSL, run `make test EX=ex01_bits` | README |
| 09:30–10:15 | Bits & byte order | `01/ex01_bits` | interview-c-cpp.md §UB |
| 10:15–11:00 | Strings & parsing | `01/ex02_strings` | |
| 11:00–11:45 | Ring buffer | `01/ex03_ringbuf` | |
| 11:45–12:30 | Allocators | `01/ex04_allocators` | |
| 12:30–13:15 | *lunch* | | |
| 13:15–14:00 | Intrusive list + LRU | `01/ex05_list_lru` | |
| 14:00–14:45 | RAII / move | `02/ex01_unique_ptr` | interview-c-cpp.md §C++ |
| 14:45–15:45 | Object model | `02/ex02_vector` | |
| 15:45–16:30 | Refcounting | `02/ex03_shared_ptr` | |
| 16:30–17:15 | Condvars | `03/ex01_bounded_queue` | |
| 17:15–18:00 | Futures | `03/ex02_thread_pool` | |
| 18:00–19:00 | *dinner* | | |
| 19:00–19:45 | Lock-free | `03/ex03_spsc_ring` (+ `MODE=release` benchmark) | |
| 19:45–20:30 | pthreads | `03/ex04_pthreads_c` | |
| 20:30–21:30 | Debugging lab I | `bug01`–`bug04` | 06/README cheat sheets |

## Sunday: OS, networking, capstone

| Time | Block | Exercises | Also read |
|---|---|---|---|
| 09:00–09:45 | Virtual memory | `04/ex01_vm` | interview-os.md §memory |
| 09:45–10:45 | Processes & IPC | `04/ex02_ipc` | interview-os.md §processes, IPC |
| 10:45–11:30 | Signals & scheduling | `04/ex03_signals_sched` | interview-os.md §scheduling |
| 11:30–12:30 | Packet parsing | `05/ex01_packet` | interview-networking.md §L2–L4 |
| 12:30–13:15 | *lunch* | | |
| 13:15–14:00 | Routing table | `05/ex02_lpm` | interview-networking.md §routing |
| 14:00–14:45 | L2 switching | `05/ex03_l2_switch` | |
| 14:45–16:15 | Event loop | `05/ex04_epoll_server` | interview-os.md §I/O models |
| 16:15–16:30 | *break* | | |
| 16:30–18:30 | Capstone | `07-capstone` | 07/README questions |
| 18:30–19:30 | *dinner* | | |
| 19:30–20:30 | Debugging lab II | `bug05`–`bug08`, `perf09_cache` | |
| 20:30–21:30 | Mock interview | Answer every **Q:** in the three docs out loud, timed | |

Running behind? Protect this core set, because it maps directly to the JD's must-haves:
`ex03_ringbuf`, `ex02_vector`, `ex01_bounded_queue`, `ex03_spsc_ring`, `ex02_ipc`,
`ex01_packet`, `ex04_epoll_server`, bug01/03/06/07. Everything else can move to the week after.

## The week after: turning fluency into mastery

| Day | Redo from a blank file (no peeking) | New depth |
|---|---|---|
| Mon | ringbuf, pool allocator | Read Linux `include/linux/kfifo.h` and `list.h` |
| Tue | Vector, UniquePtr | *Effective Modern C++* items 17–30 (move / forwarding) |
| Wed | bounded queue, SPSC ring | Stretch goal: cached-index SPSC. Benchmark it |
| Thu | run_pipeline, signalfd | Write a mini shell with pipes and `&` |
| Fri | packet parser, LPM trie | Implement DIR-24-8 or a Tree Bitmap; compare lookup rate |
| Sat | epoll server | Add a timer wheel (idle timeouts) with `timerfd` |
| Sun | capstone from scratch | Stretch: RCU-style route updates under traffic |

Optional Linux-kernel track (preferred qualifications): build a small out-of-tree
character device module in a **real Ubuntu VM or cloud instance**. The WSL2 kernel ships
without headers. Then read `drivers/net/ethernet/intel/e1000e` RX/TX ring code: it is the
kernel version of your SPSC ring and packet pool.
