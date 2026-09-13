# Operating systems internals: interview notes

The JD asks for "kernel/user space boundaries, process scheduling, virtual memory, IPC".
Each **Q:** should take about 60 seconds to answer. Exercises are in brackets.

## Kernel / user boundary

**Q: What happens on a system call (x86-64 Linux)?** User code puts the syscall number in
`rax` and args in `rdi, rsi, rdx, r10, r8, r9`, then runs `syscall`. The CPU switches to ring
0 and jumps to the kernel entry (`entry_SYSCALL_64`), which saves registers, switches to the
kernel stack and dispatches through `sys_call_table`. On return, `sysret` goes back to ring 3.
The cost is ~100 ns plus the work, more with Spectre/Meltdown mitigations (KPTI page-table
switches). The vDSO lets `clock_gettime`/`gettimeofday` run without entering the kernel.

**Q: How does the kernel safely access user pointers?** Via `copy_from_user`/`copy_to_user`,
which validate the range and handle faults through exception tables. The kernel never
dereferences a user pointer directly (SMAP/SMEP enforce this in hardware).

**Q: Interrupts vs exceptions vs syscalls?** Interrupt: asynchronous, from hardware (NIC RX,
timer). Exception: synchronous, from the CPU (page fault, divide by zero). Syscall: a
deliberate trap. Interrupt handling is split into a **top half** (hard IRQ: minimal, can't
sleep) and a **bottom half** (softirq/tasklet/workqueue/threaded IRQ). Network RX: IRQ →
schedule NAPI → softirq polls the ring in batches (interrupt mitigation).

**Q: What contexts exist in the kernel, and where can you sleep?** Process context (a
syscall on behalf of a task) can sleep, e.g. take a mutex or allocate with GFP_KERNEL.
Interrupt/softirq context cannot sleep, so it uses spinlocks and GFP_ATOMIC.

**Q: Monolithic vs microkernel? Where do RTOSes fit?** Linux is monolithic with loadable
modules (drivers run in ring 0). Microkernels (QNX, seL4) run drivers as user processes and
use message passing, which isolates faults at an IPC cost. RTOSes (FreeRTOS, Zephyr,
VxWorks) give deterministic, bounded latency, priority-preemptive scheduling, and often no
MMU/virtual memory.

## Processes and threads

**Q: Process vs thread in Linux?** Both are `task_struct`s created by `clone()`. Threads
share the address space (`CLONE_VM`), file table, and signal handlers; processes don't.
Each thread has its own stack, registers, TID and signal mask.

**Q: What do `fork` and `exec` do?** `fork` duplicates the task and marks pages copy-on-write,
so it's cheap even for big processes. `exec` replaces the address space with a new program.
File descriptors survive `exec` unless they're `O_CLOEXEC`. `vfork`/`posix_spawn` avoid even
the page-table copy. [04/ex02, 04/ex01 COW]

**Q: Zombie vs orphan?** A zombie has exited but hasn't been `wait()`ed: its PID and exit
status are kept. An orphan's parent died, so it gets reparented to init/subreaper, which
reaps it. [04/ex02]

**Q: What is a context switch?** Save registers, switch the kernel stack, switch page tables
if the address space differs (CR3; PCID avoids flushing the whole TLB), restore registers.
The hidden cost is cold caches and TLB, which is why packet threads are pinned. [04/ex03]

## Scheduling

**Q: How does Linux schedule?** Scheduling classes in priority order: stop > deadline
(`SCHED_DEADLINE`, EDF) > real-time (`SCHED_FIFO`, `SCHED_RR`, priorities 1–99) > fair
(`SCHED_OTHER`/`BATCH`/`IDLE`: CFS, EEVDF since 6.6) > idle. CFS picks the task with the
smallest virtual runtime (a red-black tree), weighted by nice (−20..19, ~10% per step).

**Q: Preemption models?** `PREEMPT_NONE` (server), `VOLUNTARY`, `PREEMPT` (desktop),
`PREEMPT_RT` (merged in 6.12: most spinlocks become sleeping rt-mutexes, threaded IRQs,
bounded latency).

**Q: How do you get low, predictable latency on Linux for a dataplane?** Isolate cores
(`isolcpus`/`nohz_full`/cpusets), pin threads (`sched_setaffinity`), move IRQs off those cores
(`/proc/irq/*/smp_affinity`), busy-poll instead of sleeping, use hugepages, pre-fault memory
(`mlockall`), avoid syscalls and allocation in the hot path, and pay attention to NUMA locality.
[04/ex03, 07]

## Virtual memory

**Q: How does address translation work?** x86-64 uses 4-level (or 5-level) page tables:
PML4 → PDPT → PD → PT → 4 KB frame (2 MB/1 GB for huge pages). The MMU walks them in
hardware and the TLB caches translations. A TLB miss costs a page walk; a page fault (no
valid PTE) enters the kernel.

**Q: Minor vs major page fault?** Minor: the page is in memory (zero page, page cache, COW
copy) and only the mapping is set up. Major: it requires I/O (swap-in, file read). Invalid
access gives SIGSEGV. [04/ex01]

**Q: What does `mmap` do?** It creates a VMA (virtual memory area) and assigns no physical
memory. Anonymous mappings back malloc for large blocks, thread stacks, and shared memory
between processes. File mappings put the page cache into your address space (zero-copy
reads). MAP_SHARED writes are visible to other processes and to the file; MAP_PRIVATE is COW.
[04/ex01, 04/ex02]

**Q: Overcommit and the OOM killer?** Linux lets allocations exceed RAM + swap (heuristic by
default). When memory truly runs out, the OOM killer picks a victim by `oom_score`.
Embedded systems often disable overcommit and preallocate everything.

**Q: Why hugepages for DPDK?** Fewer TLB entries cover large packet pools, so fewer TLB misses.
The memory is pinned (never swapped or moved), which gives stable physical addresses for DMA.

**Q: What is an IOMMU?** An MMU for devices: it translates device (DMA) addresses and isolates
devices so a buggy or malicious one can't write arbitrary RAM. VFIO needs it for user-space
drivers (DPDK).

## IPC

| Mechanism | Shape | Notes |
|---|---|---|
| pipe / FIFO | byte stream, one-way | parent↔child; EOF when all write ends close [04/ex02] |
| UNIX domain socket | stream/datagram, bidirectional | can pass fds (`SCM_RIGHTS`); used by most local daemons |
| shared memory (`mmap MAP_SHARED`, `shm_open`) | memory | fastest; you must add sync (process-shared mutex, futex, lock-free ring) [04/ex02] |
| POSIX message queue | messages with priority | kernel-buffered, bounded |
| signals | tiny async notification | only async-signal-safe calls in handlers; prefer `signalfd` [04/ex03] |
| eventfd | counter as fd | wake an event loop across threads [05/ex04] |
| netlink | kernel↔user messages | how routing daemons program the kernel FIB (`ip route`, FRR zebra) |

**Q: What is a futex?** A "fast user-space mutex". The uncontended lock/unlock is just an
atomic op in user space. Only on contention does it call `futex(FUTEX_WAIT/WAKE)`. It's the
foundation of pthread mutexes and condvars.

## I/O models

**Q: Blocking vs non-blocking vs multiplexed vs async?**
- Blocking: one thread per connection.
- Non-blocking: EAGAIN tells you to retry later.
- `select`/`poll`: O(n) per call.
- `epoll`: O(ready) with a kernel-maintained interest list; level- or edge-triggered.
- `io_uring`: submission/completion ring buffers shared with the kernel, which gives
  batched, truly asynchronous I/O with few syscalls.
[05/ex04]

**Q: Edge vs level triggered?** Level: epoll reports the fd as long as it's readable. Edge:
it reports once per transition, so you must drain until EAGAIN or you'll hang. Edge-triggered
with `EPOLLONESHOT` suits multi-threaded event loops.

**Q: What is the C10K problem and its solution?** Thread-per-connection doesn't scale
(memory for stacks, context switches). The answer is event loops (epoll), an event loop per
core with `SO_REUSEPORT`, and kernel bypass for the extreme.

## Drivers and hardware interfaces (preferred quals)

**Q: What makes up a Linux device driver?** A module (`module_init`/`module_exit`),
registration with a subsystem (a char dev via `file_operations`, a net dev via
`net_device_ops`), probe/remove matched through the device tree or PCI IDs, and IRQ
registration (`request_irq`). It uses managed resources (`devm_*`) and DMA mappings
(`dma_map_single`).

**Q: What are PCIe basics?** A point-to-point serial link with lanes (x1..x16). A device
exposes config space (vendor/device ID, BARs). BARs map device registers (MMIO) into the
CPU's address space. Interrupts are MSI/MSI-X, with one vector per queue for multi-queue
NICs. The data path is DMA: the NIC writes packets into host memory described by descriptor
rings.

**Q: I2C vs SPI vs UART?** I2C: 2 wires (SDA/SCL), addressed multi-drop, open-drain, slow
(100 kHz–3.4 MHz), for sensors/EEPROM/PMBus. SPI: 4 wires (MOSI/MISO/SCLK/CS),
full-duplex, fast (MHz–tens of MHz), one chip-select per device, for flash and ADCs.
UART: async serial console. On routers these reach optics (QSFP management over I2C),
power, fans and CPLDs.

**Q: What does secure boot look like on an embedded system?** A hardware root of trust (ROM +
fused key hash / TPM / TAm on Cisco hardware) verifies the signed bootloader, which verifies
the kernel, which verifies modules and filesystems (dm-verity). Anti-rollback counters.
Measured boot extends TPM PCRs for remote attestation. Mitigations: stack protector, ASLR,
NX/W^X, CFI, FORTIFY_SOURCE, RELRO, and memory-safe parsing of all external input. [05/ex01 fuzz test]
