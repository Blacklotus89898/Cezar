# Embedded Systems C/C++ Crash Course

[![CI](https://github.com/Blacklotus89898/Cezar/actions/workflows/ci.yml/badge.svg)](https://github.com/Blacklotus89898/Cezar/actions/workflows/ci.yml)
[![release](https://img.shields.io/github/v/release/Blacklotus89898/Cezar)](https://github.com/Blacklotus89898/Cezar/releases)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue)](LICENSE)

Interview prep for **embedded systems software roles**: C/C++ systems
programming, concurrency, memory, OS internals, networking, and Linux debugging
(GDB, Valgrind, sanitizers).

**27 exercises + a 9-program debugging lab + a capstone**, 264 tests, interview notes, and a
[**C++ mastery track**](docs/cpp/README.md) that takes rusty C++ to interview depth over 5+ weeks.

Each exercise is a header with a documented API (the header comment *is* the lesson),
an implementation file full of `TODO`s, and a test file. You make the tests pass.
Reference solutions live on the `solutions` branch, and every one of them passes under
debug, ASan+UBSan and TSan. Look only after you pass, or after a real fight:

```bash
git diff main solutions -- modules/01-c-memory/ex03_ringbuf
```

→ **Start here: [docs/lessons/](docs/lessons/README.md)**. Learn each module's material (with warm-ups)
**before** doing its exercises. Then follow [docs/SCHEDULE.md](docs/SCHEDULE.md).

## Setup (once)

Everything builds and runs **inside WSL Ubuntu 22.04**. The course uses Linux APIs (epoll,
fork, mmap, signalfd), and Valgrind doesn't exist on Windows. gcc 11, gdb 12 and
valgrind 3.18 (or newer) are all you need.

```bash
wsl -d Ubuntu-22.04
cd /mnt/c/path/to/Cezar      # wherever you cloned it
make list
make test EX=ex01_bits      # 0/7 passing: your move
```

**VS Code:** install the recommended extensions (WSL, C/C++). Then open the folder
*through WSL*: in the WSL shell run `code .`, or in VS Code run
"WSL: Connect to WSL" and open the clone. With an exercise file open:
- **Ctrl+Shift+B** runs that exercise's tests
- **Terminal → Run Task** runs the ASan / TSan variants, the scoreboard, and the lab builds
- **F5** debugs that exercise's tests in gdb, with breakpoints in your code

## The loop

```bash
make test EX=ex01_bits              # build + run one exercise (substring match)
make test EX=ex01_bits T=bswap      # only tests whose name contains "bswap"
make MODE=asan test EX=ex03_ring    # AddressSanitizer + UBSan: run before calling it done
make MODE=tsan test EX=spsc         # ThreadSanitizer for anything with threads
make gdb EX=ex05_list               # the test binary under gdb
make valgrind EX=ex04_alloc         # memcheck
make test-all                       # scoreboard of everything (scripts/grade.py)
make lab                            # build the debugging lab (module 06)
```

**Definition of done:** passes in `debug` AND `asan` (AND `tsan` if it uses threads),
and you can explain every line to an interviewer. Commit after each exercise.

## Modules

| # | Module | Exercises |
|---|--------|-----------|
| 01 | [C memory & bits](modules/01-c-memory) | bits/endianness · strings & IPv4 parsing · ring buffer (kfifo) · pool + arena allocators · intrusive list + LRU cache |
| 02 | [Modern C++](modules/02-cpp-core) | UniquePtr (RAII, move) · Vector (rule of 5, placement new, exception safety) · SharedPtr/WeakPtr (atomic refcount, CAS) |
| 03 | [Concurrency](modules/03-concurrency) | bounded MPMC queue (condvars) · thread pool (futures) · lock-free SPSC ring · pthreads + C11 atomics |
| 04 | [OS internals](modules/04-os-internals) | virtual memory, page faults, COW, guard pages · fork/exec/pipes/shared-memory mutex · signals, signalfd, affinity, nice |
| 05 | [Networking](modules/05-networking) | Ethernet/VLAN/IPv4/TCP/UDP parser + checksums (fuzzed) · LPM routing trie · L2 learning switch · edge-triggered epoll server |
| 06 | [Debugging lab](modules/06-debugging-lab) | segfault · heap overflow · use-after-free · leaks · uninit · data race · deadlock · UB · cache profiling |
| 07 | [Capstone](modules/07-capstone) | multi-worker forwarding plane: RSS dispatch → SPSC rings → parse → LPM → TTL → per-core telemetry |
| 08 | [C++ mastery](modules/08-cpp-mastery) ([lessons](docs/cpp/README.md)) | text & parsing fundamentals · Rational value type · SSO string · LRU cache (STL) · type traits & SFINAE · Optional (placement new) · Function (type erasure) · flat hash map (open addressing) |

Practice beyond the course: [LeetCode plan (★ core 60, with checkboxes)](docs/leetcode.md) · [Portfolio project: tinyrouter, a user-space IPv4 router on Linux](docs/project-tinyrouter.md) → code in [`projects/tinyrouter/`](projects/tinyrouter/README.md) · [Prep project: telemetryd, a multithreaded C++ telemetry server (CMake, thread pool, epoll, benchmarks)](projects/telemetryd/README.md)

Interview notes, each with 60-second **Q:** answers linked to exercises:
[C & C++](docs/interview-c-cpp.md) · [OS internals](docs/interview-os.md) · [Networking & routing protocols](docs/interview-networking.md)

## Skills → where it's practiced

| JD requirement | Practiced in |
|---|---|
| C/C++ systems programming | every module; 01 (C), 02 (C++) |
| Multi-threading, concurrency | 03 (all), 02/ex03, 07, 06/bug06–07 |
| Memory optimization | 01/ex03–05 (no-malloc structures), 03/ex03 (false sharing), 06/perf09, 07 |
| Asynchronous architectures | 05/ex04 (epoll event loop), 03/ex02 (futures), 04/ex03 (signalfd) |
| Kernel/user boundary, scheduling, virtual memory, IPC | 04 (all) + docs/interview-os.md |
| L2/L3, TCP/IP, routing | 05/ex01–03, 07 + docs/interview-networking.md |
| GDB, Valgrind, Git in Linux | 06 (all), `make gdb` / `make valgrind`, solutions-branch diffs |
| *Pref:* DPDK/XDP high-throughput packet processing | 07 (DPDK architecture in miniature), 03/ex03, docs |
| *Pref:* BGP, IS-IS, SR, MPLS, EVPN, telemetry | docs/interview-networking.md, 07 `snapshot()` |
| *Pref:* Python/Bash test automation, CI | `scripts/grade.py` (JUnit output), `.github/workflows/ci.yml` |
| *Pref:* PCIe/I2C/SPI, secure boot, vulnerability mitigation | docs/interview-os.md, 05/ex01 fuzz test, 06 sanitizers |

## Honest limits of this machine

WSL2's kernel ships without headers, so **kernel modules** and **DPDK/XDP on a real NIC**
aren't practical here. The capstone reproduces the DPDK design in user space instead.
For kernel-module practice use a regular Ubuntu VM (see the end of SCHEDULE.md). `perf`
isn't packaged for the WSL kernel either; use valgrind's callgrind/cachegrind (module 06).

## License

[MIT](LICENSE)
