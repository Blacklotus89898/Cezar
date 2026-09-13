# Lesson 04: Operating system internals (Linux)

**Prepares you for:** `modules/04-os-internals` (vm → ipc → signals_sched)
**JD lines:** *"In-depth understanding of operating systems internals (kernel/user space boundaries, process scheduling, virtual memory, IPC)"*

Cisco's network OSes (IOS XR, NX-OS, IOS XE) run on Linux: dozens of cooperating processes,
shared-memory databases, real-time scheduling for protocol timers, and drivers talking to
ASICs. Interviewers ask "what happens when…" questions: when you call `read()`, when you
`fork()`, when you touch a fresh `malloc`'d page, when a signal arrives.

**Contents**
1. [Kernel space vs user space, and system calls](#1-kernel-space-vs-user-space-and-system-calls)
2. [Processes: fork, exec, wait](#2-processes-fork-exec-wait)
3. [File descriptors](#3-file-descriptors)
4. [Pipes and IPC](#4-pipes-and-ipc) → ex02
5. [Virtual memory](#5-virtual-memory) → ex01
6. [Signals](#6-signals) → ex01, ex03
7. [Scheduling, CPU affinity, interrupts](#7-scheduling-cpu-affinity-interrupts) → ex03
8. [A peek into the kernel: drivers and modules](#8-a-peek-into-the-kernel-drivers-and-modules)
9. [Exercise game plans](#9-exercise-game-plans)
10. [Interview questions](#10-interview-questions)

---

## 1. Kernel space vs user space, and system calls

The CPU has privilege levels. The **kernel** runs in the most privileged mode (ring 0 on x86)
and can touch hardware and every process's memory. **User** programs run in ring 3 and can't.
To get anything done (files, network, memory, processes), a program asks the kernel through a
**system call**.

```
 user space     your program ── printf() ── libc write() wrapper
                                                   │ puts syscall number in rax, args in rdi, rsi, rdx...
                                                   │ executes the `syscall` instruction
 ═══════════════════════════════════════════════════╪══════════ privilege boundary
 kernel space                                       ▼
                entry_SYSCALL_64: save registers, switch to the kernel stack
                sys_call_table[rax] → ksys_write() → VFS → driver / socket / pipe
                return value in rax (negative = -errno) → sysret back to user mode
```
Things to know:
- A syscall costs about **100 ns to 1 µs**: the mode switch, register saves, and Spectre/Meltdown mitigations. Hot paths minimise syscalls with batching (`sendmmsg`, `io_uring`), the vDSO (`clock_gettime` runs without entering the kernel), or kernel bypass (DPDK).
- The kernel **never trusts user pointers**. It uses `copy_from_user`, which validates the address and handles faults.
- The libc wrapper returns `-1` and sets **`errno`** on failure. `errno` is thread-local and **only meaningful right after a failed call**.

```c
#include <errno.h>
#include <string.h>
#include <fcntl.h>
#include <stdio.h>

int fd = open("/nope", O_RDONLY);
if (fd < 0)
    fprintf(stderr, "open: %s (errno=%d)\n", strerror(errno), errno);   /* No such file or directory (2) */
```

**See every syscall a program makes:**
```bash
strace -f -e trace=openat,read,write,mmap ls /tmp
strace -c ls            # count syscalls and time per type
```

---

## 2. Processes: fork, exec, wait

In Linux, processes and threads are both **tasks** (`struct task_struct`). A process has a
PID, an address space, a file descriptor table, credentials, signal handlers, and one or more
threads.

### The lifecycle
```
 parent ── fork() ──┬── returns child PID in the parent
                    └── returns 0 in the child ── (optional) execvp("ls", argv) ── replaces the program
                                                         │
                                                        exit(status)
                                                         │   becomes a ZOMBIE until the parent waits
 parent ── waitpid(pid, &status, 0) ◄───────────────────┘  reaps it; decode the status
```
```c
#include <sys/wait.h>
#include <unistd.h>
#include <stdio.h>

int main(void) {
    pid_t pid = fork();
    if (pid < 0) { perror("fork"); return 1; }
    if (pid == 0) {                                   /* child */
        char *argv[] = {"echo", "hello from child", NULL};
        execvp(argv[0], argv);                        /* only returns on failure */
        perror("execvp");
        _exit(127);                                   /* _exit: skip atexit handlers & stdio flush */
    }
    int status;
    waitpid(pid, &status, 0);                         /* parent */
    if (WIFEXITED(status))
        printf("exit code %d\n", WEXITSTATUS(status));
    else if (WIFSIGNALED(status))
        printf("killed by signal %d\n", WTERMSIG(status));
}
```

### What fork copies (and doesn't)
- It copies the **address space**, but lazily, via **copy-on-write** (§5). A 2 GB process forks in milliseconds.
- It copies the **file descriptor table**, so both processes share the same open files and offsets (§3).
- Only the **calling thread** exists in the child. Mutexes held by other threads stay locked forever in the child, which is why you should call only exec or `_exit` after forking a multithreaded program.
- Why `_exit` in the child: `exit()` flushes stdio buffers that were copied from the parent, so buffered output gets printed twice.

### Zombies and orphans
- **Zombie:** the child exited, but the parent hasn't called `wait`. Only the PID and exit status remain. Too many and you run out of PIDs.
- **Orphan:** the parent died first. The child gets re-parented to init (PID 1) or a subreaper, which reaps it.
- Exit code conventions: `0` success, `1–125` errors, `126` found but not executable, `127` command not found, `128+N` killed by signal N (so 137 = SIGKILL).

---

## 3. File descriptors

A file descriptor is a small integer that indexes the process's **fd table**. It points to an
**open file description** in the kernel (file offset, flags), which points to the actual object:
a file, pipe, socket, device, eventfd, epoll instance…

```
 process fd table          kernel open file descriptions         objects
 0 stdin  ────────────►   [ offset, flags ] ──────────────►   terminal
 1 stdout ────────────►   [ offset, flags ] ──────────────►   terminal
 2 stderr ────────────►                                        (same)
 3        ────────────►   [ offset=120, O_RDONLY ] ───────►   /etc/hosts
 4        ────────────►   [ pipe read end ] ──────────────►   pipe buffer (64 KB)
```
"Everything is a file": the same `read`/`write`/`close`/`poll` work on files, pipes and sockets.

### read and write can do less than you asked
```c
ssize_t n = read(fd, buf, sizeof buf);
/* n > 0 : got n bytes (possibly FEWER than requested; normal for pipes and sockets)
   n == 0: end of file / the other side closed
   n < 0 : error; if errno == EINTR a signal interrupted it (retry); EAGAIN on non-blocking fds */
```
The robust write loop you'll write many times:
```c
ssize_t write_all(int fd, const char *p, size_t n) {
    size_t done = 0;
    while (done < n) {
        ssize_t w = write(fd, p + done, n - done);
        if (w < 0) {
            if (errno == EINTR) continue;
            return -1;
        }
        done += (size_t)w;
    }
    return (ssize_t)done;
}
```

### dup2 and O_CLOEXEC
- `dup2(oldfd, newfd)` makes `newfd` refer to the same open file as `oldfd`. That's how shells redirect: `dup2(pipe_write_end, STDOUT_FILENO)` in the child before `exec`, so the program's stdout goes into the pipe.
- File descriptors **survive `exec`** unless marked close-on-exec (`O_CLOEXEC`, `SOCK_CLOEXEC`, `pipe2(fds, O_CLOEXEC)`). A leaked fd in a child process can keep a pipe or socket open forever.
- An fd leak (not closing) eventually hits the per-process limit (`ulimit -n`, often 1024), and then `open`/`accept` fail with `EMFILE`.

---

## 4. Pipes and IPC

### A pipe is a one-way byte stream with a kernel buffer
```c
int fds[2];
pipe(fds);         /* fds[0] = READ end, fds[1] = WRITE end.  Mnemonic: 0 = stdin-like, 1 = stdout-like */
```
- When the buffer is full (64 KB by default), `write` blocks. When it's empty, `read` blocks.
- **EOF rule:** `read` returns 0 only when **every** copy of the write end, in every process, is closed.
- Writing to a pipe whose read ends are all closed raises **SIGPIPE** (which kills the process by default), or `EPIPE` if SIGPIPE is ignored.

### Capturing a child's output (ex02 `run_capture`)
```
            parent                                   child
 pipe() → fds[0] (r), fds[1] (w)
 fork() ──────────────────────────────────────────►  has copies of BOTH ends
 close(fds[1])   ← must! or read never sees EOF      close(fds[0])
                                                     dup2(fds[1], 1)   stdout → pipe
                                                     close(fds[1])     (fd 1 still refers to the pipe)
 read(fds[0]) until 0  ◄──────── bytes ──────────    execvp(program)   → writes to stdout
 close(fds[0])                                       exits → last write end closes → parent gets EOF
 waitpid(child)
```
**Deadlock trap:** if the parent stops reading when its buffer is full, the child fills the 64 KB pipe and blocks forever in `write`, while the parent blocks in `waitpid`. Always drain until EOF, and discard extra bytes if you must.

### A two-process pipeline, `a | b` (ex02 `run_pipeline`)
```
          pipe ab                      pipe cap
 child A: stdout → ab[1]    child B: stdin ← ab[0], stdout → cap[1]      parent: reads cap[0]
```
**Every process must close every pipe end it doesn't use.** If the parent (or child A) keeps `ab[0]` or `ab[1]` open, then `b` never sees EOF on stdin (`wc`, `sort` wait forever), and the parent never sees EOF on `cap`. This is the #1 pipeline bug.

### Shared memory between processes
```c
#include <sys/mman.h>
struct shared { pthread_mutex_t mu; long counter; };

struct shared *s = mmap(NULL, sizeof *s, PROT_READ | PROT_WRITE,
                        MAP_SHARED | MAP_ANONYMOUS, -1, 0);    /* BEFORE fork: children inherit it */
pthread_mutexattr_t a;
pthread_mutexattr_init(&a);
pthread_mutexattr_setpshared(&a, PTHREAD_PROCESS_SHARED);      /* required for a mutex used across processes */
pthread_mutex_init(&s->mu, &a);
/* fork children; each: lock, s->counter++, unlock */
```
- `MAP_SHARED`: all processes map the **same physical pages**, so writes are visible to everyone.
- It's the fastest IPC (zero copies), but **you** provide synchronisation.
- For unrelated processes, use `shm_open("/name", ...)` + `ftruncate` + `mmap`.

### The IPC menu
| Mechanism | Shape | Typical use |
|---|---|---|
| pipe | byte stream, one way, related processes | shell pipelines, child output |
| UNIX domain socket | stream/datagram, two-way, can **pass fds** | local daemons talking (most common) |
| shared memory | raw memory | high-volume state (routing and interface databases in NOS) |
| POSIX message queue | discrete messages with priorities | small commands |
| signals | tiny async notification | "reload config" (SIGHUP), "terminate" |
| eventfd | 64-bit counter as an fd | wake an epoll loop |
| netlink socket | kernel ↔ user messages | routing daemons installing routes in the kernel |

---

## 5. Virtual memory

### Every process sees its own address space
```
 process A virtual         page table A          physical RAM          page table B     process B virtual
 0x400000 [code] ────────► frame 7  ◄─────────────────────────────────── frame 7 ◄────── [code] 0x400000
 0x7ff000 [stack] ───────► frame 42                                     (shared libc pages, read-only)
                                     frame 42 ← only A can reach it
```
- Memory is split into **pages** (4 KB; huge pages are 2 MB or 1 GB).
- The **MMU** (hardware) translates virtual → physical on every access using the **page tables** (x86-64 has 4 levels: PML4 → PDPT → PD → PT).
- The **TLB** caches recent translations. A TLB miss costs a page-table walk, and a context switch between processes changes the tables. (Huge pages mean fewer TLB entries per GB, which is why DPDK uses them.)
- Benefits: isolation (A can't read B), every process gets the same simple layout, overcommit, shared libraries mapped once, copy-on-write.

### Demand paging and page faults
`mmap` or a large `malloc` only **reserves virtual address space**. No physical memory is used until the first touch:
```
 touch page → MMU finds no valid entry → PAGE FAULT (CPU exception) → kernel:
     valid region, first touch  → allocate a zeroed frame, map it     = MINOR fault (fast, no I/O)
     file page in page cache    → map it                               = minor fault
     page swapped out / file page not cached → read from disk          = MAJOR fault (slow)
     address not in any region, or wrong permission                   → SIGSEGV
```
You can count faults with `getrusage(RUSAGE_SELF, &ru)`: `ru.ru_minflt` and `ru.ru_majflt`. Real-time code **pre-faults** its memory and `mlockall`s it, so the hot path never takes a fault.

### /proc/self/maps: the process's memory regions (VMAs)
```
address range              perms offset   dev   inode    path
55d0c8a4b000-55d0c8a4d000  r--p  00000000 08:01 131      /usr/bin/cat     ← ELF headers, rodata
55d0c8a4d000-55d0c8a52000  r-xp  00002000 08:01 131      /usr/bin/cat     ← code: executable, not writable
55d0c8a57000-55d0c8a58000  rw-p  0000b000 08:01 131      /usr/bin/cat     ← .data/.bss
55d0ca1d9000-55d0ca1fa000  rw-p  00000000 00:00 0        [heap]
7f2d4c000000-7f2d4c021000  rw-p  00000000 00:00 0                         ← anonymous mmap (big malloc, thread stack)
7ffd1c9b0000-7ffd1c9d1000  rw-p  00000000 00:00 0        [stack]
```
`perms`: r/w/x, plus `p` (private, COW) or `s` (shared). Code should be `r-x` and data `rw-`, never both writable and executable (**W^X**, a security mitigation).

### mmap
```c
#include <sys/mman.h>
size_t len = 16 * 4096;
char *m = mmap(NULL, len, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
if (m == MAP_FAILED) { perror("mmap"); }       /* NOT NULL: MAP_FAILED is (void*)-1 */
m[0] = 1;                                      /* first touch → minor fault */
munmap(m, len);
```
Kinds of mapping:
- **anonymous private:** heap-like memory.
- **anonymous shared:** shared with children after fork.
- **file private:** loads code; writes are COW.
- **file shared:** writes go to the file (zero-copy file I/O).

### Copy-on-write fork
```
 after fork:   parent PTE ─┐
                           ├──► frame 9 (marked READ-ONLY in both)
               child  PTE ─┘
 child writes → page fault → kernel copies frame 9 to frame 31, points the child's PTE at 31 (RW)
               parent PTE ───► frame 9      child PTE ───► frame 31    (now independent)
```
With **MAP_SHARED** there is no COW: both keep pointing to the same frame, so writes are visible to both. ex01 has you prove both behaviours.

### mprotect and guard pages
```c
mprotect(m + 4096, 4096, PROT_NONE);   /* the second page: any access → SIGSEGV */
```
Uses: thread-stack guard pages (stack overflow crashes cleanly instead of corrupting the heap), ASan-style redzones, JIT W^X flipping, catching buffer overruns.

### Overcommit and the OOM killer
Linux lets you `malloc` more than RAM + swap, betting you won't touch it all. When memory really runs out, the **OOM killer** picks a process to kill. Embedded systems often disable overcommit and preallocate at boot.

---

## 6. Signals

A signal is an asynchronous notification delivered to a process or thread.

| Signal | Default | Typical cause |
|---|---|---|
| SIGSEGV | core dump | invalid memory access |
| SIGBUS | core | bad alignment or mmap past end of file |
| SIGFPE | core | integer divide by zero |
| SIGABRT | core | `abort()`, failed `assert` |
| SIGINT | terminate | Ctrl+C |
| SIGTERM | terminate | polite "please exit" (`kill PID`) |
| SIGKILL / SIGSTOP | kill / stop | **can't be caught or ignored** |
| SIGPIPE | terminate | writing to a pipe or socket with no reader |
| SIGCHLD | ignore | a child changed state (exited) |
| SIGHUP | terminate | terminal closed; daemons use it to reload config |
| SIGUSR1/2 | terminate | application-defined |
| SIGALRM | terminate | `alarm()` timer |

### Installing a handler: use sigaction, not signal
```c
#include <signal.h>
#include <string.h>

static volatile sig_atomic_t got_usr1 = 0;

static void on_usr1(int sig) {
    (void)sig;
    got_usr1 = 1;                   /* ONLY touch volatile sig_atomic_t or call async-signal-safe functions */
}

int main(void) {
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_usr1;
    sigemptyset(&sa.sa_mask);       /* extra signals to block while the handler runs */
    sa.sa_flags = SA_RESTART;       /* auto-restart some syscalls interrupted by this signal */
    sigaction(SIGUSR1, &sa, NULL);  /* third arg can save the old disposition, to restore later */
    raise(SIGUSR1);                 /* send to self; the handler runs before raise returns */
    return got_usr1 ? 0 : 1;
}
```

### Why handlers are dangerous
A signal can interrupt your code **between any two instructions**, including in the middle of `malloc` or `printf`, which hold internal locks. If the handler calls `printf`, it can deadlock or corrupt state. So:
- Handlers may only call **async-signal-safe** functions (`write`, `_exit`, `kill`, … but not `printf`, `malloc` or mutex operations).
- Communicate with the main code through a `volatile sig_atomic_t` flag, the **self-pipe trick** (the handler `write`s a byte to a pipe watched by poll), or **signalfd** (below).

### Masks, pending signals, coalescing
- Each thread has a **signal mask** (`pthread_sigmask`). Blocked signals stay **pending** until unblocked.
- Standard signals **don't queue**: if SIGUSR1 arrives twice while blocked, it's delivered once.

### signalfd: signals as readable events (the modern Linux way)
```c
#include <sys/signalfd.h>
sigset_t set;
sigemptyset(&set);
sigaddset(&set, SIGTERM);
pthread_sigmask(SIG_BLOCK, &set, NULL);        /* 1. block it: no async handler will run */
int sfd = signalfd(-1, &set, SFD_CLOEXEC);     /* 2. an fd that becomes readable when it's pending */
/* 3. put sfd in poll/epoll with your sockets */
struct signalfd_siginfo si;
read(sfd, &si, sizeof si);                     /* si.ssi_signo, si.ssi_pid (the sender) */
```
No handler and no reentrancy problems, and it integrates with the event loop. Daemons do this.

### Escaping a SIGSEGV (ex01 guard page test)
```c
#include <setjmp.h>
static sigjmp_buf jb;
static void on_segv(int s) { (void)s; siglongjmp(jb, 1); }   /* jump back out of the handler */

/* install on_segv for SIGSEGV with sigaction, then: */
if (sigsetjmp(jb, 1) == 0) {   /* returns 0 the first time; 1 = saves & restores the signal mask */
    guard_page[0] = 1;         /* faults → handler → siglongjmp */
} else {
    /* we land here after the fault */
}
```
Normal programs shouldn't recover from SIGSEGV. This is for learning, and for special runtimes.

---

## 7. Scheduling, CPU affinity, interrupts

### Thread states
```
          ┌─────── preempted / time slice over ───────┐
          ▼                                            │
 new ─► RUNNABLE (in the run queue) ── scheduled ──► RUNNING ── exit ──► zombie
          ▲                                            │
          └── woken (I/O done, lock free, signal) ── SLEEPING (blocked in read, futex, sleep)
```

### Linux scheduling classes (highest priority first)
| Class | Policies | Behaviour |
|---|---|---|
| deadline | `SCHED_DEADLINE` | runtime/period/deadline reservations (EDF) |
| real-time | `SCHED_FIFO`, `SCHED_RR` | static priority 1–99, always beats normal tasks. FIFO runs until it blocks; RR adds time slices. Needs CAP_SYS_NICE / root |
| fair | `SCHED_OTHER` (normal), `SCHED_BATCH`, `SCHED_IDLE` | CFS / EEVDF (since kernel 6.6): picks the task that has had the least weighted CPU time |

- **nice** (−20 … 19) sets the weight within the fair class. Each step is roughly 10% of CPU share. Unprivileged users can only **raise** niceness (lower priority).
- A runaway `SCHED_FIFO` priority-99 thread can starve the whole machine (the kernel's RT throttling leaves a little time for others by default).

### Context switch cost
It saves and restores registers, switches the kernel stack, and switches page tables if the address space differs. The direct cost is a few µs; the hidden cost is **cold caches and TLB** afterwards. That's why dataplane threads avoid sleeping and migrating.

### CPU affinity and isolation for low latency
```c
#define _GNU_SOURCE
#include <sched.h>
cpu_set_t set;
CPU_ZERO(&set);
CPU_SET(3, &set);
sched_setaffinity(0, sizeof set, &set);   /* 0 = the calling thread; for other threads: pthread_setaffinity_np */
int cpu = sched_getcpu();                 /* now 3 */
```
The recipe for a deterministic packet-processing core:
1. isolate the core from the general scheduler (`isolcpus=`, `nohz_full=`, cpusets),
2. pin the worker thread to it,
3. steer IRQs to other cores (`/proc/irq/*/smp_affinity`),
4. busy-poll instead of sleeping,
5. pre-fault and lock memory (`mlockall`), and use hugepages,
6. keep NUMA locality: the NIC, memory and core on the same socket.

### Interrupts
Hardware (a NIC saying "packets arrived", a timer tick) raises an **interrupt**. The CPU stops the current task and runs the handler in **interrupt context**, where it can't sleep.
- **Top half** (hard IRQ): minimal work. Acknowledge the device, schedule the rest.
- **Bottom half** (softirq, tasklet, workqueue, threaded IRQ): the bulk of the work, with interrupts enabled.
- Networking: IRQ → schedule **NAPI** → the softirq **polls** the RX ring in batches, keeping interrupts off while traffic is heavy (interrupt mitigation) → IP stack → socket.

### Preemption and real-time
- Preemption models: `PREEMPT_NONE` (throughput, servers), `VOLUNTARY`, `PREEMPT` (desktop), **`PREEMPT_RT`** (merged upstream in 6.12: most spinlocks become sleeping rt-mutexes, IRQs run as threads, bounded latency).
- An **RTOS** (FreeRTOS, Zephyr, VxWorks, QNX) offers deterministic priority-preemptive scheduling, bounded interrupt latency, often no MMU, static allocation, and priority inheritance on mutexes.

---

## 8. A peek into the kernel: drivers and modules

(Preferred qualification. Know the vocabulary, even if you can't build modules on WSL2.)

```c
/* hello.c: the minimal loadable kernel module */
#include <linux/module.h>
#include <linux/init.h>
static int __init hello_init(void) { pr_info("hello\n"); return 0; }
static void __exit hello_exit(void) { pr_info("bye\n"); }
module_init(hello_init);
module_exit(hello_exit);
MODULE_LICENSE("GPL");
/* build against kernel headers; insmod hello.ko; dmesg; rmmod hello */
```
- **Character device:** implements `struct file_operations { .open, .read, .write, .unlocked_ioctl, .mmap }`, so user space can use it through `/dev/foo`.
- **Network driver:** implements `struct net_device_ops` (`ndo_open`, `ndo_start_xmit`), manages RX/TX **descriptor rings** (the kernel version of your ring buffer), allocates `sk_buff`s, and uses NAPI polling.
- **PCIe device:** probed by vendor and device ID. BARs map device registers into memory (MMIO: `ioread32`/`iowrite32`). MSI-X gives an interrupt per queue. DMA lets the device write packets straight into RAM (`dma_map_single`, with the IOMMU for isolation).
- **I2C/SPI:** slow buses to sensors, EEPROMs, optics management and CPLDs, via the kernel's i2c/spi subsystems.
- Kernel code rules: no libc, no floating point, small fixed stacks (8–16 KB), can't sleep in atomic context, every allocation says whether it may sleep (`GFP_KERNEL` vs `GFP_ATOMIC`).
- User-space drivers: **UIO/VFIO** let DPDK drive a NIC from user space.

---

## Warm-ups

- **W1. strace.** Run `strace -f -e trace=clone,execve,wait4,pipe2,dup2 sh -c 'echo hi | wc -c'`. Find the `pipe2`, the two `clone`s (forks), the `dup2`s and the `execve`s. Draw the fd diagram.
- **W2. fork + exit code.** A child that exits with 42. The parent prints `WEXITSTATUS`. Then make the child `abort()` and print `WTERMSIG`.
- **W3. Parent → child pipe.** The parent writes "hello" into a pipe; the child reads it and prints it. Close the right ends. What happens if the parent forgets to close the write end and the child reads in a loop until EOF?
- **W4. maps and faults.** `mmap` 1000 pages, print `ru_minflt` before and after touching them all, then print your own `/proc/self/maps` and find the region.
- **W5. Signals.** Install a SIGINT handler that sets a flag. The main loop prints a dot every 200 ms until the flag is set, then prints "clean shutdown". Press Ctrl+C.

<details><summary>W3 solution + answer</summary>

```c
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

int main(void) {
    int fds[2];
    pipe(fds);
    pid_t pid = fork();
    if (pid == 0) {
        close(fds[1]);                               /* child only reads */
        char buf[64];
        ssize_t n;
        while ((n = read(fds[0], buf, sizeof buf)) > 0)
            fwrite(buf, 1, (size_t)n, stdout);
        close(fds[0]);
        _exit(0);
    }
    close(fds[0]);                                   /* parent only writes */
    write(fds[1], "hello\n", 6);
    close(fds[1]);                                   /* → child's read returns 0 (EOF) */
    waitpid(pid, NULL, 0);
}
```
If the parent **doesn't** close `fds[1]`, the child's `read` never returns 0 (a write end is still open), so the child blocks forever, and the parent blocks forever in `waitpid`: a deadlock. Note that the child must close *its own* copy of the write end too.
</details>

<details><summary>W4 solution</summary>

```c
#include <stdio.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <unistd.h>

static long minflt(void) { struct rusage r; getrusage(RUSAGE_SELF, &r); return r.ru_minflt; }

int main(void) {
    long ps = sysconf(_SC_PAGESIZE);
    size_t n = 1000;
    char *m = mmap(NULL, n * ps, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    printf("mapped at %p\n", (void *)m);
    long before = minflt();
    for (size_t i = 0; i < n; i++) m[i * ps] = 1;
    printf("faults while touching: %ld\n", minflt() - before);   /* ~1000 (fewer with transparent huge pages) */
    FILE *f = fopen("/proc/self/maps", "r");
    char line[512];
    while (fgets(line, sizeof line, f)) fputs(line, stdout);
    fclose(f);
}
```
</details>

---

## 9. Exercise game plans

### ex01_vm (≈60 min)
1. `count_mappings`: `fopen("/proc/self/maps")` and count `'\n'`.
2. `find_mapping`: `fgets` each line. `sscanf(line, "%lx-%lx %4s %*s %*s %*s%n", &lo, &hi, perms, &consumed)`. The `%n` stores how many characters were consumed, so the path starts at `line + consumed` (skip spaces, strip `\n`). The match rule is `lo <= addr < hi`.
3. `minor_faults`: `getrusage(RUSAGE_SELF)` → `ru_minflt`.
4. `touch_pages`: take a fault count, write one byte per page (`p[i * pagesize]`), take the difference.
5. `child_write_visible(shared)`: `mmap` one page with `MAP_SHARED` or `MAP_PRIVATE`, write `'P'`, fork. The child writes `'C'` and `_exit`s. The parent `waitpid`s, reads the byte, and `munmap`s.
6. `guard_page_faults`: `mmap` 2 pages, `mprotect` the second to `PROT_NONE`, `sigaction(SIGSEGV)` saving the old one, the `sigsetjmp`/`siglongjmp` pattern from §6, restore the old handler, `munmap`. Mark the result variable `volatile`.

### ex02_ipc (≈75 min)
1. Write a static helper `drain(fd, out, size)`: read until 0, retrying on `EINTR`, copying while there's room, **discarding the rest**, always NUL-terminating.
2. `run_capture`: follow the §4 diagram exactly. Decode the status: `WIFEXITED` → `WEXITSTATUS`, `WIFSIGNALED` → `128 + WTERMSIG`.
3. `run_pipeline`: two pipes, two forks. Child A: `dup2(ab[1], 1)`. Child B: `dup2(ab[0], 0)` and `dup2(cap[1], 1)`. **Each child closes all 4 original fds after its dup2s.** The parent closes `ab[0]`, `ab[1]` and `cap[1]`, drains `cap[0]`, and waits for both.
4. `shm_parallel_count`: §4 shared memory. Fork N children that each lock, increment and unlock `iters` times, then `_exit(0)`. Wait for all, read the counter, destroy and unmap.
The test `capture_does_not_leak_fds` counts `/proc/self/fd` entries before and after, so close everything.

### ex03_signals_sched (≈45 min)
1. `count_sigusr1`: `sigaction` saving the old disposition, zero the counter, `raise` n times, read the counter, restore.
2. `signalfd_roundtrip`: block SIGUSR2 **before** forking (otherwise the signal might arrive while unblocked, and its default action kills you). `signalfd`, fork (the child does `kill(getppid(), SIGUSR2); _exit(0);`), `poll` with a 2000 ms timeout, `read` a `struct signalfd_siginfo`, fill in the outputs, `waitpid`, `close`, and restore the old mask. Use `goto` cleanup labels for the error paths.
3. `pin_to_cpu`: `CPU_ZERO`/`CPU_SET`, `sched_setaffinity(0, ...)`, return `sched_getcpu()`. `allowed_cpu_count`: `sched_getaffinity` + `CPU_COUNT`.
4. `nice_checked`: `errno = 0; v = nice(inc); if (v == -1 && errno) fail`.
5. `current_policy_name`: `switch (sched_getscheduler(0))`.

---

## 10. Interview questions
1. What happens, step by step, when a user program calls `read()` on a file?
2. What's the difference between user mode and kernel mode? Why can't user code touch hardware?
3. What exactly does `fork()` copy? Why is it fast even for a huge process?
4. What is a zombie process? What is an orphan? How do you avoid zombies?
5. `fork` + `exec` vs `posix_spawn`/`vfork`: why do the alternatives exist?
6. Explain a file descriptor, and what `dup2` does. How does shell redirection work?
7. Why might a pipeline like `cmd | wc -l` hang when you implement it yourself?
8. List the IPC mechanisms on Linux and when you'd pick each.
9. Explain virtual memory, page tables and the TLB. What's a minor vs major page fault?
10. What happens when you `malloc(1 GB)` and never touch it? And when you touch it?
11. What is copy-on-write? How would you demonstrate it?
12. What is `mmap` used for? What's the difference between MAP_SHARED and MAP_PRIVATE?
13. Why can't you call `printf` in a signal handler? What are the alternatives?
14. How does the Linux CFS scheduler decide who runs? What are SCHED_FIFO and SCHED_RR?
15. How would you get low, predictable latency for a packet-processing thread on Linux?
16. What's the difference between the top half and bottom half of an interrupt? What is NAPI?
17. What is priority inversion, and how do RTOSes deal with it?
18. What is an IOMMU, and why does DPDK/VFIO need one?

**Now start coding:** `make test EX=ex01_vm`.
