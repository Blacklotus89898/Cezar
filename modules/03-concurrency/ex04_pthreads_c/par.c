#include "par.h"

#include <pthread.h>
#include <sched.h>
#include <string.h>

void spin_lock(spinlock_t *s)
{
    for (int spins = 0; atomic_flag_test_and_set_explicit(&s->locked, memory_order_acquire); spins++) {
        if (spins >= 64) {
            sched_yield(); /* holder is probably descheduled: let it run */
            spins = 0;
        }
    }
}

void spin_unlock(spinlock_t *s)
{
    atomic_flag_clear_explicit(&s->locked, memory_order_release);
}

int spin_trylock(spinlock_t *s)
{
    return !atomic_flag_test_and_set_explicit(&s->locked, memory_order_acquire);
}

struct hist_job {
    const uint8_t *data;
    size_t n;
    uint64_t local[256]; /* private: no sharing between threads */
};

static void *hist_worker(void *arg)
{
    struct hist_job *job = arg;
    memset(job->local, 0, sizeof job->local);
    for (size_t i = 0; i < job->n; i++)
        job->local[job->data[i]]++;
    return NULL;
}

int parallel_histogram(const uint8_t *data, size_t n, int nthreads, uint64_t hist[256])
{
    if (nthreads < 1)
        nthreads = 1;
    pthread_t tids[nthreads];
    struct hist_job jobs[nthreads];
    size_t chunk = n / (size_t)nthreads;
    int started = 0, rc = 0;

    for (int t = 0; t < nthreads; t++) {
        jobs[t].data = data + (size_t)t * chunk;
        jobs[t].n = (t == nthreads - 1) ? n - (size_t)t * chunk : chunk; /* last takes remainder */
        if (pthread_create(&tids[t], NULL, hist_worker, &jobs[t]) != 0) {
            rc = -1;
            break;
        }
        started++;
    }
    for (int t = 0; t < started; t++)
        pthread_join(tids[t], NULL);
    if (rc != 0)
        return rc;

    memset(hist, 0, 256 * sizeof hist[0]);
    for (int t = 0; t < nthreads; t++)
        for (int b = 0; b < 256; b++)
            hist[b] += jobs[t].local[b];
    return 0;
}

struct turn_state {
    pthread_mutex_t mu;
    pthread_cond_t cv;
    int next; /* next index to write */
    int n;
    int *out, *who;
};

struct turn_arg {
    struct turn_state *st;
    int parity; /* 0 = even thread, 1 = odd thread */
};

static void *turn_worker(void *p)
{
    struct turn_arg *a = p;
    struct turn_state *st = a->st;
    pthread_mutex_lock(&st->mu);
    for (;;) {
        while (st->next < st->n && st->next % 2 != a->parity)
            pthread_cond_wait(&st->cv, &st->mu); /* releases mu while sleeping */
        if (st->next >= st->n)
            break;
        st->out[st->next] = st->next;
        st->who[st->next] = a->parity;
        st->next++;
        pthread_cond_broadcast(&st->cv); /* broadcast: the other thread must see the done state too */
    }
    pthread_mutex_unlock(&st->mu);
    return NULL;
}

int alternate(int *out, int *who, int n)
{
    struct turn_state st = {.next = 0, .n = n, .out = out, .who = who};
    pthread_mutex_init(&st.mu, NULL);
    pthread_cond_init(&st.cv, NULL);
    struct turn_arg even = {&st, 0}, odd = {&st, 1};
    pthread_t te, to;
    if (pthread_create(&te, NULL, turn_worker, &even) != 0)
        return -1;
    if (pthread_create(&to, NULL, turn_worker, &odd) != 0) {
        pthread_mutex_lock(&st.mu);
        st.n = 0; /* make the even thread quit */
        pthread_cond_broadcast(&st.cv);
        pthread_mutex_unlock(&st.mu);
        pthread_join(te, NULL);
        return -1;
    }
    pthread_join(te, NULL);
    pthread_join(to, NULL);
    pthread_cond_destroy(&st.cv);
    pthread_mutex_destroy(&st.mu);
    return 0;
}
