# Lesson 06: Debugging & profiling on Linux

**Prepares you for:** `modules/06-debugging-lab` (and makes every other module faster)
**JD lines:** *"Extensive hands-on experience developing, debugging, and profiling software in Linux environments using tools such as GDB, Valgrind, and Git"*

Interviews for these roles often include a scenario: *"a process crashes once a day in the
field"*, *"memory grows until the box reboots"*, *"throughput halves when we add cores"*.
They want a **method** and the **right tool**, not heroics. This lesson gives you both.

**Contents**
1. [A method that works on any bug](#1-a-method-that-works-on-any-bug)
2. [Let the compiler find bugs first](#2-let-the-compiler-find-bugs-first)
3. [GDB in depth: an annotated session](#3-gdb-in-depth-an-annotated-session)
4. [Core dumps: post-mortem debugging](#4-core-dumps-post-mortem-debugging)
5. [Debugging threads and hangs](#5-debugging-threads-and-hangs)
6. [AddressSanitizer: reading a report](#6-addresssanitizer-reading-a-report)
7. [UndefinedBehaviorSanitizer](#7-undefinedbehaviorsanitizer)
8. [Valgrind memcheck: reading a report](#8-valgrind-memcheck-reading-a-report)
9. [ThreadSanitizer: reading a report](#9-threadsanitizer-reading-a-report)
10. [strace, ltrace, /proc](#10-strace-ltrace-proc)
11. [Profiling: finding where time goes](#11-profiling-finding-where-time-goes)
12. [git bisect: finding the commit that broke it](#12-git-bisect-finding-the-commit-that-broke-it)
13. [Interview scenarios](#13-interview-scenarios)
14. [Lab game plan](#14-lab-game-plan)

---

## 1. A method that works on any bug

```
 1. REPRODUCE      make it happen on demand (same input, loop it, stress it, shrink timing windows)
 2. MINIMISE       smallest input / fewest steps / smallest code that still fails
 3. OBSERVE        the right tool for the symptom (table below), not printf everywhere
 4. HYPOTHESISE    one specific, testable explanation ("def points into the freed array")
 5. VERIFY         prove it with the tool (watchpoint, ASan stack), don't guess-and-patch
 6. FIX + GUARD    fix the root cause, add a regression test, run the tool again
```

| Symptom | First tool |
|---|---|
| Crash (SIGSEGV/SIGABRT) | **gdb** `bt`, or a core dump |
| "Sometimes wrong", memory corruption | **ASan** (+ UBSan) |
| Memory keeps growing / leak | **LSan** (inside ASan) or **valgrind --leak-check=full**; massif for growth over time |
| Garbage values, differs by -O level | **valgrind** (uninitialised values), **UBSan** |
| Wrong results only with threads | **TSan** |
| Hang, 0% CPU | **gdb attach** → `thread apply all bt` (deadlock / waiting) |
| Hang, 100% CPU | gdb attach / perf top (infinite loop, livelock, spinlock) |
| Slow | `time`, **perf** / **callgrind**, **cachegrind** |
| "What is it doing with the OS?" | **strace** (syscalls), `/proc/PID/*` |
| "It worked last week" | **git bisect** |

**Build for debugging:** `-g` (debug info), `-O0` or `-Og` (variables not optimised away), `-fno-omit-frame-pointer` (reliable stack traces). This repo's `MODE=debug` does exactly that.

---

## 2. Let the compiler find bugs first

```bash
gcc -Wall -Wextra -Wshadow -Wconversion -Wformat=2 -Werror ...
```
Warnings that are almost always real bugs:
- `-Wuninitialized` / `-Wmaybe-uninitialized`
- `-Wformat`: `printf("%d", some_long)`
- `-Wsign-compare`: `if (int_i < size)` where `i` can be negative
- `-Wshadow`: an inner variable hides an outer one
- `-Wreturn-type`: a missing return
- `-Warray-bounds`, `-Wstringop-overflow`: provable overruns
- "comparison is always true due to limited range of data type": a hidden logic bug

Also:
- **Static analysers:** `gcc -fanalyzer` (C), `clang --analyze`, `clang-tidy`, `cppcheck`. Cisco-scale codebases run Coverity or similar in CI.
- **`assert(cond)`** documents and checks invariants in debug builds (compiled out with `-DNDEBUG`). Assert on things that "can't happen", not on input validation.

---

## 3. GDB in depth: an annotated session

Take this buggy program (similar to lab bug01):
```c
/* crash.c */
#include <stdio.h>
#include <string.h>
struct iface { char name[16]; unsigned mtu; };
static struct iface table[2] = {{"eth0", 1500}, {"eth1", 9000}};

static struct iface *find(const char *n) {
    for (int i = 0; i < 2; i++)
        if (strcmp(table[i].name, n) == 0) return &table[i];
    return NULL;
}
static void set_mtu(const char *n, unsigned mtu) {
    struct iface *i = find(n);
    i->mtu = mtu;
}
int main(void) {
    set_mtu("eth1", 1500);
    set_mtu("eth7", 9000);
    printf("done\n");
}
```
```bash
gcc -g -O0 crash.c -o crash
gdb -q ./crash
```
```text
(gdb) run
Program received signal SIGSEGV, Segmentation fault.
0x0000555555555219 in set_mtu (n=0x55555555600d "eth7", mtu=9000) at crash.c:14
14          i->mtu = mtu;                          ← the faulting line, with the argument values

(gdb) bt                                           ← BACKTRACE: how did we get here?
#0  set_mtu (n=0x55555555600d "eth7", mtu=9000) at crash.c:14
#1  0x000055555555525e in main () at crash.c:18

(gdb) p i                                          ← print a variable
$1 = (struct iface *) 0x0                          ← NULL: find() returned "not found"

(gdb) p *i
Cannot access memory at address 0x0

(gdb) frame 1                                      ← move up to main's frame
#1  main () at crash.c:18
18          set_mtu("eth7", 9000);

(gdb) p table                                      ← inspect globals: which names exist?
$2 = {{name = "eth0", '\000' <repeats 11 times>, mtu = 1500}, {name = "eth1", ..., mtu = 1500}}
```
**Root cause, in one sentence:** `find()` returns NULL for an unknown interface, and `set_mtu` dereferences it without checking.

### Stepping through code
```text
(gdb) break set_mtu            ← stop whenever set_mtu is called   (also: break crash.c:14)
(gdb) run
Breakpoint 1, set_mtu (n="eth1", mtu=1500) at crash.c:12
(gdb) next                     ← execute this line, stepping OVER calls
(gdb) step                     ← step INTO the call on this line
(gdb) finish                   ← run until the current function returns (prints the return value)
(gdb) info locals              ← all local variables
(gdb) continue                 ← run to the next breakpoint
(gdb) break set_mtu if mtu == 9000     ← conditional breakpoint
(gdb) tbreak main              ← one-shot breakpoint
(gdb) info breakpoints / delete 2 / disable 1
```

### Watchpoints: "who changed this value?"
The most underused gdb feature, and the killer tool for memory corruption:
```text
(gdb) watch table[1].mtu       ← hardware watchpoint: stop when this memory is WRITTEN
(gdb) continue
Hardware watchpoint 2: table[1].mtu
Old value = 9000
New value = 1500
set_mtu (...) at crash.c:14    ← stopped exactly at the line that wrote it
(gdb) rwatch x                 ← stop on READ;  awatch = read or write
(gdb) watch -l ptr->field      ← -l: watch the address, even after ptr goes out of scope
```

### Looking at memory and data
```text
p/x val            hex                p/t val       binary          p/d val     decimal
p arr[2]@4         4 elements from arr[2]              p *ptr@len    an array behind a pointer
x/16xb buf         16 bytes in hex at buf              x/4xw buf     4 32-bit words
x/s str            as a string                          x/10i $pc     10 instructions at the program counter
ptype struct iface show a type's layout                 p sizeof(struct iface)
p $rip / info registers                                 display var   print var at every stop
set var i->mtu = 1 modify state and continue
```

### Handy extras
- `layout src` or `tui enable` gives a split screen with the source (Ctrl+X A toggles it).
- `gdb -q --args ./prog arg1 arg2` passes arguments.
- `start` means run to `main` and stop.
- A `~/.gdbinit` with `set pagination off` and `set print pretty on` makes life nicer.
- **VS Code F5** (configured in this repo) is gdb with a GUI: breakpoints, variables, call stack, watch expressions.

---

## 4. Core dumps: post-mortem debugging

A crash in the field won't happen under your debugger. A **core dump** is a snapshot of the process's memory at the moment of the crash.
```bash
ulimit -c unlimited                       # allow cores in this shell
cat /proc/sys/kernel/core_pattern         # where they go; on Ubuntu it may pipe to apport
sudo sysctl -w kernel.core_pattern=core.%e.%p     # write core.<exe>.<pid> in the cwd
./crash                                   # Segmentation fault (core dumped)
gdb ./crash core.crash.12345              # same binary (with -g) + core
(gdb) bt                                  # exactly the stack at the crash
(gdb) frame 0
(gdb) p i
```
- With systemd: `coredumpctl list`, then `coredumpctl gdb <pid>`.
- Production builds are usually stripped. Keep the **unstripped binary or separate debug symbols** (`objcopy --only-keep-debug`) for every release, so field cores can be analysed later.
- An `abort()` from `assert` or a detected double free also produces a core. The backtrace goes through `raise` and `abort`; walk `up` to your code.

---

## 5. Debugging threads and hangs

```text
(gdb) info threads                  ← list threads, * marks the current one
(gdb) thread 3                      ← switch to thread 3
(gdb) thread apply all bt           ← backtrace of EVERY thread (step one for any hang)
(gdb) set scheduler-locking on      ← while stepping, freeze other threads
```
**Attach to a hung process:**
```bash
gdb -p $(pgrep myprog)         # or: gdb -p 12345
(gdb) thread apply all bt
(gdb) detach                   # let it continue (or: kill)
```
Reading a deadlock backtrace:
```text
Thread 2:  #0 __lll_lock_wait ()  #1 pthread_mutex_lock ()  #2 move_route (from=blue, to=red) at bug07.cpp:31
Thread 3:  #0 __lll_lock_wait ()  #1 pthread_mutex_lock ()  #2 move_route (from=red, to=blue) at bug07.cpp:31
→ both blocked acquiring their SECOND lock, each holding the first one the other wants: ABBA
```
`pstack PID` or `eu-stack -p PID` give a quick all-threads backtrace without an interactive session.

---

## 6. AddressSanitizer: reading a report

ASan instruments every memory access at compile time and keeps **shadow memory** that records which bytes are valid. Freed memory is quarantined and **redzones** surround each allocation. It's ~2× slower, and it stops at the first error with a precise report.
```bash
gcc -g -fsanitize=address,undefined -fno-omit-frame-pointer prog.c -o prog     # or: make MODE=asan
```
A report, annotated:
```text
==4242==ERROR: AddressSanitizer: heap-use-after-free on address 0x603000000048   ← WHAT kind of bug
WRITE of size 4 at 0x603000000048 thread T0                                        ← read/write, size
    #0 0x5555... in main bug03_use_after_free.c:40                                 ← WHERE: the bad access
                                                                                     (your line: start here)
0x603000000048 is located 8 bytes inside of 24-byte region [0x603000000040,0x603000000058)
freed by thread T0 here:                                                           ← WHO FREED it
    #0 0x7fff... in realloc
    #1 0x5555... in table_add bug03_use_after_free.c:27
    #2 0x5555... in main bug03_use_after_free.c:38
previously allocated by thread T0 here:                                            ← WHO ALLOCATED it
    #0 0x7fff... in realloc
    #1 0x5555... in table_add bug03_use_after_free.c:27
SUMMARY: AddressSanitizer: heap-use-after-free bug03_use_after_free.c:40 in main
```
How to read it: **bug type → access stack → free stack → allocation stack**. The story here: `main` wrote through a pointer into a block that `realloc` (called from `table_add`) had already freed.

| Report | Meaning |
|---|---|
| `heap-buffer-overflow` | read or write past a malloc'd block ("0 bytes to the right of N-byte region" = off-by-one) |
| `stack-buffer-overflow` | past a local array |
| `global-buffer-overflow` | past a global/static array |
| `heap-use-after-free` | touching freed memory |
| `double-free` / `attempting free on address which was not malloc()-ed` | free errors |
| `stack-use-after-return` / `stack-use-after-scope` | a pointer to a dead local (the second needs no special flags) |
| `detected memory leaks` (LeakSanitizer, at exit) | "Direct leak of 48 byte(s) in 3 object(s) allocated from: …" |

ASan **cannot** see uninitialised reads (use valgrind or MSan), and some bugs inside non-instrumented libraries.

---

## 7. UndefinedBehaviorSanitizer

```text
bug08_undefined_behavior.c:17:20: runtime error: signed integer overflow: 2147483647 + 1 cannot be represented in type 'int'
bug08_undefined_behavior.c:26:23: runtime error: shift exponent 32 is too large for 32-bit type 'unsigned int'
bug08_undefined_behavior.c:37:13: runtime error: index 5 out of bounds for type 'unsigned int [5]'
```
- It catches: signed overflow, bad shifts, out-of-bounds indexing of known-size arrays, null dereference, misaligned pointer use, invalid enum/bool values, division by zero, and `unreachable` being reached.
- By default it prints and continues. `-fno-sanitize-recover=undefined` makes it abort (this repo does that).
- It's cheap. Combine it with ASan (`-fsanitize=address,undefined`).

Why UB bugs "only happen in release": the optimiser **assumes UB never happens**. `if (x + 1 < x)` can only be true via signed overflow, so gcc -O2 deletes the branch. The code is "correct" at -O0 and silently wrong at -O2.

---

## 8. Valgrind memcheck: reading a report

Valgrind runs your **unmodified** binary on a synthetic CPU and tracks every bit (20–50× slower). No recompile is needed, but build with `-g` for line numbers. Don't run ASan-built binaries under valgrind.
```bash
valgrind --leak-check=full --show-leak-kinds=all --track-origins=yes --track-fds=yes ./prog
```
```text
==5151== Conditional jump or move depends on uninitialised value(s)         ← branched on garbage
==5151==    at 0x1091E5: report (bug05_uninit.c:37)
==5151==    by 0x109270: main (bug05_uninit.c:48)
==5151==  Uninitialised value was created by a stack allocation              ← thanks to --track-origins
==5151==    at 0x109229: main (bug05_uninit.c:43)

==5151== Invalid write of size 1                                              ← heap overflow
==5151==    at 0x4849E4C: strcat (vg_replace_strmem.c:...)
==5151==    by 0x1091B3: make_peer_label (bug02_heap_overflow.c:24)
==5151==  Address 0x4a8e04c is 0 bytes after a block of size 12 alloc'd      ← "0 bytes after" = off by one
==5151==    at 0x4843828: malloc
==5151==    by 0x109184: make_peer_label (bug02_heap_overflow.c:21)

==5151== HEAP SUMMARY:
==5151==     in use at exit: 2,400 bytes in 150 blocks
==5151== 2,400 bytes in 150 blocks are definitely lost in loss record 1 of 1  ← a real leak
==5151==    at 0x4843828: malloc
==5151==    by 0x1091D2: parse_rule (bug04_leaks.c:21)
==5151== FILE DESCRIPTORS: 54 open (3 std) at exit.                          ← with --track-fds: fd leak
```
Leak categories:
- **definitely lost:** no pointer to the block remains. A leak; fix it.
- **indirectly lost:** only reachable from a definitely-lost block. Fixing the parent fixes these.
- **possibly lost:** only an interior pointer points into it. Investigate.
- **still reachable:** a pointer still exists at exit (globals, caches). Usually OK.

Other valgrind tools: **helgrind** / **drd** (thread errors), **massif** (heap usage over time: "what's growing?"), **cachegrind** and **callgrind** (§11).

**ASan vs valgrind:** ASan is fast and catches stack/global overflows, but needs a recompile. Valgrind needs no recompile and catches **uninitialised** reads, but it's slow and heap-only for overflows. Use both.

---

## 9. ThreadSanitizer: reading a report

TSan instruments memory accesses and lock operations and finds **data races** by happens-before analysis. It reports races that exist even when the output looks correct. It's 5–15× slower, with a lot of memory overhead. You can't combine it with ASan.
```bash
g++ -g -fsanitize=thread -O1 prog.cpp -o prog -pthread      # or: make MODE=tsan
```
```text
WARNING: ThreadSanitizer: data race (pid=777)
  Write of size 8 at 0x7ffc... by thread T2:                          ← access #1
    #0 rx_worker(Stats&, int) bug06_data_race.cpp:26
  Previous write of size 8 at 0x7ffc... by thread T1:                 ← access #2 (conflicting)
    #0 rx_worker(Stats&, int) bug06_data_race.cpp:26
  Location is stack of main thread.                                    ← which object
  Thread T2 (tid=780, running) created by main thread at:
    #0 pthread_create
    #1 main bug06_data_race.cpp:40
SUMMARY: ThreadSanitizer: data race bug06_data_race.cpp:26 in rx_worker
```
How to read it: **two access stacks that conflict + the object + where the threads were created**. Ask which lock (or atomic) should have protected that object.

```text
WARNING: ThreadSanitizer: lock-order-inversion (potential deadlock)
  Cycle in lock order graph: M1 (blue.mu) => M2 (red.mu) => M1
  Mutex M2 acquired here while holding mutex M1 in thread T1: ...
  Mutex M1 acquired here while holding mutex M2 in thread T2: ...
```
This is reported from lock **order**, even if the program never actually deadlocked. That's why it belongs in CI.

---

## 10. strace, ltrace, /proc

```bash
strace -f -tt -e trace=network,file ./server      # -f follow threads/children, -tt timestamps
strace -p PID                                      # attach: what syscall is it stuck in?
strace -c ./prog                                   # syscall counts and time summary
ltrace ./prog                                      # library calls (malloc, strcmp, ...)
```
Typical findings: `open("/etc/foo.conf") = -1 ENOENT` (wrong config path), a hang in `futex(...)` (waiting on a lock or condvar), in `read(3,` (waiting on a socket or pipe), in `epoll_wait` (idle event loop), or thousands of tiny `write`s (missing buffering).

`/proc/PID/` is a live view of any process:
| File | Shows |
|---|---|
| `status` | state, VmRSS (resident memory), threads, signal masks, voluntary/involuntary context switches |
| `maps`, `smaps` | memory regions and per-region RSS |
| `fd/` | open file descriptors (`ls -l /proc/PID/fd`) |
| `task/TID/stat` | per-thread CPU and state |
| `stack` (root) | the kernel stack: where it's blocked inside the kernel |
| `limits` | ulimits (max fds, core size) |

Also: `ss -tanp` (sockets and their states), `lsof -p PID`, `top -H -p PID` (per-thread CPU), `vmstat 1`, `pidstat -w 1` (context switches).

---

## 11. Profiling: finding where time goes

**Rule one: measure before optimising.** Intuition about hotspots is usually wrong.

### Wall-clock basics
```bash
time ./prog                  # real (wall), user (CPU in user space), sys (CPU in the kernel)
# real >> user+sys → waiting (I/O, locks, sleep).  sys high → syscall-heavy.  user ≈ real×N → parallel
```

### perf (on real Linux; not packaged for the WSL2 kernel)
```bash
perf stat ./prog               # cycles, instructions, IPC, branch-misses, cache-misses
perf record -g ./prog && perf report      # sampled call graph: where CPU time goes
perf top -p PID                # live hottest functions
perf c2c record/report         # false sharing detection (cache line contention)
```
Flame graphs (`perf script | stackcollapse | flamegraph`) show where the time goes at a glance: wide = expensive.

### callgrind (works in WSL): exact call counts and costs
```bash
valgrind --tool=callgrind ./prog small
callgrind_annotate callgrind.out.<pid> | head -30     # functions sorted by instruction count ("Ir")
# kcachegrind gives a GUI if available
```

### cachegrind: simulated CPU cache behaviour
```bash
valgrind --tool=cachegrind --cache-sim=yes ./prog small
cg_annotate cachegrind.out.<pid>
```
```text
I   refs:      1,234,567,890
D1  misses:        4,321,000  ( 3.2% of data refs)     ← L1 data cache misses
LLd misses:        2,100,000  ( 1.6% )                 ← last-level misses: each costs ~100 ns
```
A high LL miss rate means pointer chasing, a wrong traversal order, or fat records. Fix it with contiguous arrays, struct-of-arrays, hot/cold field splitting, or row-major loops (lab perf09 demonstrates all three).

### Performance numbers to reason with
L1 ≈ 1 ns · branch mispredict ≈ 5 ns · L2 ≈ 4 ns · L3 ≈ 15 ns · RAM ≈ 100 ns · syscall ≈ 0.1–1 µs · context switch ≈ 2–5 µs · 4K page fault ≈ 1–2 µs · datacenter RTT ≈ 0.5 ms.

---

## 12. git bisect: finding the commit that broke it

```bash
git bisect start
git bisect bad                 # the current commit is broken
git bisect good v2.3           # this tag worked
# git checks out a middle commit → build + test → then:
git bisect good    # or: git bisect bad
# ... ~log2(N) steps later: "abc123 is the first bad commit"
git bisect run ./scripts/test.sh    # fully automatic: exit 0 = good, 1 = bad, 125 = skip
git bisect reset
```
Other Git skills interviewers expect:
- `git log -p -- path` (a file's history)
- `git blame -L 40,60 file.c` (who changed these lines, and why)
- `git stash`
- `git rebase -i` to clean up commits before review
- `git cherry-pick` to backport a fix to a release branch
- `git diff main solutions -- dir` (you're already using it)

---

## 13. Interview scenarios

Practice answering each in about 2 minutes: tool, steps, and what you'd expect to see.

1. **"Our daemon segfaults about once a day in production."** Enable core dumps with symbols preserved, `gdb binary core` → `bt`, inspect the variables. If the stack looks nonsensical (memory corruption), reproduce under ASan in a lab with recorded traffic. Add a watchpoint for the corrupted field. Check recent changes with git log/bisect.
2. **"Memory usage grows 50 MB a day."** Confirm with a VmRSS trend (`/proc/PID/status`). Is it a real leak or a cache/fragmentation? Run under LSan/valgrind in a lab: "definitely lost" stacks. Use massif or heaptrack for the allocation sites that grow. Check error paths and container growth (maps never pruned). Also check fds (`ls /proc/PID/fd | wc -l`).
3. **"Packet counters are occasionally off by a few."** A data race on counters: run TSan. Fix with per-thread counters or atomics. Make sure snapshot readers tolerate concurrent updates.
4. **"The system hangs under load; CPU goes to 0."** Deadlock or starvation. `gdb -p` → `thread apply all bt`. Look for threads in `__lll_lock_wait` holding locks, and check the lock ordering. TSan lock-order-inversion in CI. `strace -p` for blocked syscalls.
5. **"Throughput doesn't improve past 4 cores."** Measure per-core utilisation (`top -H`, `mpstat`). If cores are idle: lock contention (perf lock / off-CPU analysis). If busy: false sharing (perf c2c), a shared allocator, a single queue. Fixes: per-core data, RSS, `alignas(64)`, batching.
6. **"It works at -O0 but gives wrong answers at -O2."** Undefined behaviour or an uninitialised variable. Run UBSan + ASan, and valgrind for uninitialised reads. Compare with `-O2 -fno-strict-aliasing` / `-fwrapv` to narrow down the class of bug.
7. **"Latency spikes of 20 ms every few seconds."** Look for page faults (pre-fault / mlock), GC-like cleanup work, logging to disk, timer interactions (Nagle + delayed ACK), CPU migration / frequency scaling, and noisy neighbours. `perf sched`, `strace -T`, and pinning plus isolation experiments.

---

## 14. Lab game plan

For each program in `modules/06-debugging-lab` (see its README):
1. Read only the header comment (the symptom). **Don't read the code yet.**
2. Build with the suggested mode and run the named tool.
3. From the tool output alone, write down the file:line and your one-sentence hypothesis.
4. Now read the code and confirm. Fix it.
5. Re-run the same tool, which must now be clean. Compare with `git diff main solutions -- modules/06-debugging-lab`.
6. Say the root cause out loud, as you would in an interview.

Suggested order: bug01 (gdb) → bug02 (valgrind **and** ASan, compare the reports) → bug03 (ASan's three stacks) → bug04 (valgrind leak + fd tracking) → bug05 (valgrind origins; note that ASan misses it) → bug06 (TSan) → bug07 (gdb attach + TSan) → bug08 (debug vs release + UBSan) → perf09 (time, then cachegrind).

**Next:** `make lab`, then follow the table in `modules/06-debugging-lab/README.md`.
