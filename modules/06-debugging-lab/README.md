# Module 06 — Debugging & profiling lab

The job description says *"developing, debugging, and profiling software in Linux
environments using tools such as GDB, Valgrind"*. Interviews for these roles often
include "here's a crash / a race / a leak — walk me through finding it". This lab
builds the muscle memory.

**Rules:** for each program, (1) reproduce, (2) find the root cause **with the tool
named** before reading the code closely, (3) fix it, (4) prove the fix with the
same tool. Write down the one-sentence root cause — that's your interview answer.

```bash
make lab                 # debug builds  -> build/debug/lab/
make MODE=asan lab       # ASan + UBSan  -> build/asan/lab/
make MODE=tsan lab       # TSan          -> build/tsan/lab/
make MODE=release lab    # -O2           -> build/release/lab/
```

| Program | Symptom | Primary tool |
|---|---|---|
| `bug01_crash` | segfault applying config | **gdb**, core dumps |
| `bug02_heap_overflow` | works… until it doesn't | **valgrind memcheck**, **ASan** |
| `bug03_use_after_free` | garbage counter | **ASan** (read all 3 stacks) |
| `bug04_leaks` | slow memory + fd growth | **valgrind --leak-check / --track-fds**, LSan |
| `bug05_uninit` | wrong link state, differs by -O level | **valgrind --track-origins** (ASan can't) |
| `bug06_data_race` | counters off, rare crash | **TSan** |
| `bug07_deadlock` | occasional hang | **gdb attach** + `thread apply all bt`, **TSan** |
| `bug08_undefined_behavior` | debug ≠ release output | **UBSan**, `-O0` vs `-O2` |
| `perf09_cache` | same Big-O, 10× slower | **cachegrind**, **callgrind**, `time` |

## GDB cheat sheet (the 20 commands that matter)

```text
gdb -q --args ./prog arg1          start under gdb          run / r              run
bt  (backtrace)  bt full           call stack (+ locals)    frame N / up / down  move in stack
info locals / info args            what's in scope          p expr / p *ptr / p arr[3]@4
p/x val   x/16xb ptr               hex / examine memory     ptype var            show type
break file.c:42   break func       breakpoints              tbreak               one-shot bp
break foo if n == 7                conditional bp           watch var / rwatch   stop when written/read
next (n) / step (s) / finish       step over / into / out   until / advance 60   run to line
continue (c)                       resume                   info breakpoints / delete N
info threads / thread N            threads                  thread apply all bt  every thread's stack
gdb -p PID                         attach to running proc   detach / kill
set var x = 5                      change state             display expr         print on every stop
```

Core dumps on WSL / Ubuntu:

```bash
ulimit -c unlimited
cat /proc/sys/kernel/core_pattern          # if it pipes to apport/systemd-coredump:
sudo sysctl -w kernel.core_pattern=core.%e.%p
./build/debug/lab/bug01_crash              # Segmentation fault (core dumped)
gdb ./build/debug/lab/bug01_crash core.bug01_crash.<pid>   # then: bt
```

## Valgrind cheat sheet

```bash
valgrind --leak-check=full --show-leak-kinds=all --track-origins=yes --track-fds=yes ./prog
valgrind --tool=helgrind ./prog            # races/lock order (slower cousin of TSan)
valgrind --tool=cachegrind --cache-sim=yes ./prog && cg_annotate cachegrind.out.*
valgrind --tool=callgrind ./prog && callgrind_annotate callgrind.out.*
valgrind --tool=massif ./prog && ms_print massif.out.*   # heap usage over time
```

Leak kinds: **definitely lost** (no pointer left — a real leak), **indirectly lost**
(reachable only from a definitely-lost block), **possibly lost** (interior pointer),
**still reachable** (pointer exists at exit — usually globals/caches, often fine).

## Sanitizers vs Valgrind (know this table for interviews)

| | ASan | UBSan | TSan | MSan (clang) | Valgrind memcheck |
|---|---|---|---|---|---|
| How | compile-time instrumentation + shadow memory | compile-time checks | instrumentation, happens-before analysis | instrumentation | dynamic binary translation — no recompile |
| Slowdown | ~2× | small | 5–15× | ~3× | 20–50× |
| Heap/stack/global overflow | ✅ | – | – | – | heap only |
| Use-after-free / leaks | ✅ / ✅ (LSan) | – | – | – | ✅ / ✅ |
| Uninitialised reads | ❌ | – | – | ✅ | ✅ |
| Data races / deadlocks | – | – | ✅ | – | helgrind/drd |
| Signed overflow, bad shifts | – | ✅ | – | – | ❌ |
| Can combine with | UBSan | ASan/TSan | UBSan | – | nothing (don't run sanitized binaries under valgrind) |
