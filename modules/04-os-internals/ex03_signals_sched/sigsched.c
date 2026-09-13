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

static volatile sig_atomic_t g_hits;

static void on_usr1(int sig)
{
    (void)sig;
    g_hits++; /* async-signal-safe: only touch a sig_atomic_t */
}

int count_sigusr1(int n)
{
    struct sigaction sa, old;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_usr1;
    sigemptyset(&sa.sa_mask);
    if (sigaction(SIGUSR1, &sa, &old) != 0)
        return -1;
    g_hits = 0;
    for (int i = 0; i < n; i++)
        raise(SIGUSR1); /* delivered before raise() returns */
    int hits = g_hits;
    sigaction(SIGUSR1, &old, NULL);
    return hits;
}

int signalfd_roundtrip(int *signo, pid_t *sender_pid, pid_t *child_pid)
{
    sigset_t mask, oldmask;
    sigemptyset(&mask);
    sigaddset(&mask, SIGUSR2);
    /* Must block BEFORE fork, else the signal could arrive with default action (terminate). */
    if (pthread_sigmask(SIG_BLOCK, &mask, &oldmask) != 0)
        return -1;
    int rc = -1;
    int sfd = signalfd(-1, &mask, SFD_CLOEXEC);
    if (sfd < 0)
        goto restore;

    pid_t pid = fork();
    if (pid < 0)
        goto close_fd;
    if (pid == 0) {
        kill(getppid(), SIGUSR2);
        _exit(0);
    }
    *child_pid = pid;

    struct pollfd pfd = {.fd = sfd, .events = POLLIN};
    int pr;
    do {
        pr = poll(&pfd, 1, 2000);
    } while (pr < 0 && errno == EINTR);
    if (pr == 1) {
        struct signalfd_siginfo si;
        if (read(sfd, &si, sizeof si) == (ssize_t)sizeof si) {
            *signo = (int)si.ssi_signo;
            *sender_pid = (pid_t)si.ssi_pid;
            rc = 0;
        }
    }
    int st;
    waitpid(pid, &st, 0);
close_fd:
    close(sfd);
restore:
    pthread_sigmask(SIG_SETMASK, &oldmask, NULL);
    return rc;
}

int pin_to_cpu(int cpu)
{
    cpu_set_t set;
    CPU_ZERO(&set);
    CPU_SET(cpu, &set);
    if (sched_setaffinity(0, sizeof set, &set) != 0) /* pid 0 = calling thread */
        return -1;
    return sched_getcpu(); /* affinity takes effect immediately for the caller */
}

int allowed_cpu_count(void)
{
    cpu_set_t set;
    if (sched_getaffinity(0, sizeof set, &set) != 0)
        return -1;
    return CPU_COUNT(&set);
}

int nice_checked(int inc, int *new_nice)
{
    errno = 0;
    int v = nice(inc);
    if (v == -1 && errno != 0)
        return -1;
    *new_nice = v;
    return 0;
}

const char *current_policy_name(void)
{
    switch (sched_getscheduler(0)) {
    case SCHED_OTHER: return "SCHED_OTHER";
    case SCHED_FIFO: return "SCHED_FIFO";
    case SCHED_RR: return "SCHED_RR";
    case SCHED_BATCH: return "SCHED_BATCH";
    case SCHED_IDLE: return "SCHED_IDLE";
    default: return "UNKNOWN";
    }
}
