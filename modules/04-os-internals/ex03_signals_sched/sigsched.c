#include "sigsched.h"

#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <string.h>
#include <sys/signalfd.h>
#include <sys/wait.h>
#include <unistd.h>


int count_sigusr1(int n)
{
    (void)n;
    return -1; /* TODO */
}

int signalfd_roundtrip(int *signo, pid_t *sender_pid, pid_t *child_pid)
{
    (void)signo;
    (void)sender_pid;
    (void)child_pid;
    return -1; /* TODO: block → signalfd → fork (child kills parent) → poll → read → cleanup */
}

int pin_to_cpu(int cpu)
{
    (void)cpu;
    return -1; /* TODO: CPU_ZERO/CPU_SET, sched_setaffinity, sched_getcpu */
}

int allowed_cpu_count(void)
{
    return -1; /* TODO */
}

int nice_checked(int inc, int *new_nice)
{
    (void)inc;
    (void)new_nice;
    return -1; /* TODO: errno = 0 before, check (v == -1 && errno) after */
}

const char *current_policy_name(void)
{
    return "UNKNOWN"; /* TODO: sched_getscheduler(0) */
}
