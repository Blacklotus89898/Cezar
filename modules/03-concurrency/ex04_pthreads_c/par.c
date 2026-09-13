#include "par.h"

#include <pthread.h>
#include <sched.h>
#include <string.h>

void spin_lock(spinlock_t *s)
{
    (void)s; /* TODO: test_and_set in a loop, back off with sched_yield() */
}

void spin_unlock(spinlock_t *s)
{
    (void)s; /* TODO */
}

int spin_trylock(spinlock_t *s)
{
    (void)s;
    return 0; /* TODO */
}


int parallel_histogram(const uint8_t *data, size_t n, int nthreads, uint64_t hist[256])
{
    /* TODO: split into nthreads chunks (last takes the remainder), one pthread each,
     * private per-thread histograms, join, merge. */
    memset(hist, 0, 256 * sizeof hist[0]);
    return -1;
}


int alternate(int *out, int *who, int n)
{
    (void)out;
    (void)who;
    (void)n;
    return -1; /* TODO */
}
