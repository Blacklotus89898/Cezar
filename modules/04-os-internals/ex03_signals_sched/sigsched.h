/*
 * ex03_signals_sched — signals done right, and talking to the scheduler.
 *
 * Signals:
 *   - Use sigaction(), never signal() (portability + SA_RESTART control).
 *   - A handler may only call async-signal-safe functions (no printf, no malloc,
 *     no mutex locks). Communicate with `volatile sig_atomic_t` flags, a
 *     self-pipe, or — best on Linux — signalfd().
 *   - signalfd: block the signal with sigprocmask/pthread_sigmask so it stays
 *     pending, then read it as a struct signalfd_siginfo from an fd you can put
 *     in poll/epoll alongside sockets. No handler, no reentrancy problems.
 *   - Standard signals don't queue: two SIGUSR1 while blocked → delivered once.
 *
 * Scheduling:
 *   - SCHED_OTHER (CFS/EEVDF, nice -20..19), SCHED_FIFO/SCHED_RR (real-time,
 *     priority 1..99, need CAP_SYS_NICE), SCHED_DEADLINE.
 *   - CPU affinity (sched_setaffinity) pins a thread to cores — packet-processing
 *     threads are pinned so their caches stay warm and they avoid migrations.
 *   - nice() can legitimately return -1, so errno must be cleared before the call
 *     and checked after. Same trap exists for strtol, getpriority, readdir.
 */
#ifndef EX03_SIGSCHED_H
#define EX03_SIGSCHED_H

#include <sys/types.h>

/* Install a SIGUSR1 handler (sigaction) that increments a volatile sig_atomic_t,
 * send SIGUSR1 to this process n times with raise(), restore the previous
 * disposition, and return how many times the handler ran. */
int count_sigusr1(int n);

/* Block SIGUSR2, create a signalfd for it, fork a child that sends SIGUSR2 to the
 * parent and exits, poll() the signalfd (2 s timeout), read one signalfd_siginfo.
 * Restore the signal mask, close the fd, reap the child.
 * On success returns 0 and sets *signo and *sender_pid (== the child's pid,
 * also returned in *child_pid). Returns -1 on error or timeout. */
int signalfd_roundtrip(int *signo, pid_t *sender_pid, pid_t *child_pid);

/* Pin the calling thread to `cpu`, then return the CPU it's actually running on
 * (sched_getcpu), or -1 on error. */
int pin_to_cpu(int cpu);

/* Number of CPUs in this thread's affinity mask, or -1. */
int allowed_cpu_count(void);

/* Increase niceness by inc using nice(). Correctly distinguishes a new nice value
 * of -1 from an error. Returns 0 and sets *new_nice, or -1 on error. */
int nice_checked(int inc, int *new_nice);

/* Name of this thread's scheduling policy: "SCHED_OTHER", "SCHED_FIFO",
 * "SCHED_RR", "SCHED_BATCH", "SCHED_IDLE", or "UNKNOWN". */
const char *current_policy_name(void);

#endif
