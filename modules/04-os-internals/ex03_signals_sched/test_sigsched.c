#include "sigsched.h"
#include "test.h"

#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <unistd.h>

TEST(sigaction_handler_counts)
{
    CHECK_EQ(count_sigusr1(1), 1);
    CHECK_EQ(count_sigusr1(10), 10);
    /* previous disposition restored: default for SIGUSR1 is terminate, so check it
     * is back to SIG_DFL rather than actually raising it */
    struct sigaction cur;
    sigaction(SIGUSR1, NULL, &cur);
    CHECK(cur.sa_handler == SIG_DFL);
}

TEST(signalfd_reports_sender)
{
    int signo = 0;
    pid_t sender = 0, child = -1;
    CHECK_EQ(signalfd_roundtrip(&signo, &sender, &child), 0);
    CHECK_EQ(signo, SIGUSR2);
    CHECK(child > 0);
    CHECK_EQ(sender, child);
    sigset_t now;
    pthread_sigmask(SIG_SETMASK, NULL, &now);
    CHECK_EQ(sigismember(&now, SIGUSR2), 0); /* mask restored */
}

TEST(affinity_pins_thread)
{
    int n = allowed_cpu_count();
    CHECK(n >= 1);
    CHECK(n <= (int)sysconf(_SC_NPROCESSORS_CONF));
    cpu_set_t saved;
    sched_getaffinity(0, sizeof saved, &saved);
    int target = -1;
    for (int c = CPU_SETSIZE - 1; c >= 0; c--) {
        if (CPU_ISSET(c, &saved)) { target = c; break; }
    }
    CHECK(target >= 0);
    CHECK_EQ(pin_to_cpu(target), target);
    CHECK_EQ(allowed_cpu_count(), 1);
    sched_setaffinity(0, sizeof saved, &saved); /* restore */
}

TEST(nice_can_only_go_up_unprivileged_but_checked)
{
    int v = 99;
    CHECK_EQ(nice_checked(0, &v), 0);
    int base = v;
    CHECK_EQ(nice_checked(1, &v), 0);
    CHECK_EQ(v, base + 1 > 19 ? 19 : base + 1);
}

TEST(default_policy)
{
    CHECK_STREQ(current_policy_name(), "SCHED_OTHER");
}
