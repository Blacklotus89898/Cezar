# Embedded Systems C/C++ Crash Course

Weekend prep for **Cisco — Software Developer, Embedded Systems II**: C/C++ systems
programming, concurrency, memory, OS internals, networking, and Linux debugging
(GDB, Valgrind, sanitizers).

Every exercise is a header with a documented API, an implementation file full of
`TODO`s, and a test file. You make the tests pass. Reference solutions live on the
`solutions` branch — only look after you pass (or after a real fight):

```bash
git diff main solutions -- modules/01-c-memory/ex03_ringbuf
```

## Setup (once)

Everything builds and runs **inside WSL Ubuntu** (Linux APIs: epoll, fork, mmap,
signalfd; Valgrind doesn't exist on Windows).

```bash
wsl -d Ubuntu-22.04
sudo apt install -y build-essential gdb valgrind python3     # already done on this machine
cd /mnt/c/Users/songy/Cezar
make list
```

VS Code: install the **WSL** extension, then from the WSL shell run `code .` so
IntelliSense, the terminal, and debugging all use the Linux toolchain.

## The loop

```bash
make test EX=ex01_bits              # build + run one exercise
make test EX=ex01_bits T=bswap      # only tests whose name contains "bswap"
make MODE=asan test EX=ex03_ring    # AddressSanitizer + UBSan: run this before calling it done
make MODE=tsan test EX=spsc         # ThreadSanitizer for anything with threads
make gdb EX=ex05_list               # debug the test binary
make valgrind EX=ex04_alloc         # memcheck
make test-all                       # scoreboard of everything
```

**Definition of done for an exercise:** passes in `debug` AND `asan` (AND `tsan` if
it uses threads), and you can explain every line to an interviewer.

## Progress

| # | Module | Exercises | Status |
|---|--------|-----------|--------|
| 01 | C memory & bits | bits/endianness · strings & IPv4 parsing · ring buffer · pool+arena allocators · intrusive list + LRU | ready |
| 02 | Modern C++ | UniquePtr · Vector (rule of 5) · SharedPtr/WeakPtr | ready |
| 03 | Concurrency | bounded MPMC queue · thread pool · lock-free SPSC ring · pthreads/C11 atomics | ready |
| 04 | OS internals | virtual memory & page faults · fork/exec/pipes/shm · signals & scheduling | ready |
| 05 | Networking | packet parsing & checksums · LPM routing table · L2 MAC learning · epoll server | in progress |
| 06 | Debugging lab | gdb / valgrind / ASan / TSan on deliberately broken programs | in progress |
| 07 | Capstone | multi-threaded packet forwarding pipeline with telemetry | pending |
