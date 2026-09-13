#include "par.h"
#include "test.h"

#include <pthread.h>
#include <time.h>

static spinlock_t g_lock = SPINLOCK_INIT;
static long g_counter;

static void *bump(void *arg)
{
    long iters = (long)(intptr_t)arg;
    for (long i = 0; i < iters; i++) {
        spin_lock(&g_lock);
        g_counter++; /* data race unless the spinlock works — TSan will tell you */
        spin_unlock(&g_lock);
    }
    return NULL;
}

TEST(spinlock_trylock_semantics)
{
    spinlock_t s = SPINLOCK_INIT;
    CHECK_EQ(spin_trylock(&s), 1);
    CHECK_EQ(spin_trylock(&s), 0);
    spin_unlock(&s);
    CHECK_EQ(spin_trylock(&s), 1);
    spin_unlock(&s);
}

TEST(spinlock_mutual_exclusion)
{
    enum { T = 4 };
    const long iters = 50000;
    pthread_t th[T];
    g_counter = 0;
    for (int i = 0; i < T; i++)
        pthread_create(&th[i], NULL, bump, (void *)(intptr_t)iters);
    for (int i = 0; i < T; i++)
        pthread_join(th[i], NULL);
    CHECK_EQ(g_counter, T * iters);
}

static void serial_hist(const uint8_t *d, size_t n, uint64_t h[256])
{
    memset(h, 0, 256 * sizeof h[0]);
    for (size_t i = 0; i < n; i++)
        h[d[i]]++;
}

TEST(histogram_matches_serial)
{
    size_t n = 1000003; /* prime: uneven chunks */
    uint8_t *data = malloc(n);
    CHECK(data != NULL);
    uint32_t x = 2463534242u;
    for (size_t i = 0; i < n; i++) {
        x ^= x << 13; x ^= x >> 17; x ^= x << 5;
        data[i] = (uint8_t)x;
    }
    uint64_t want[256], got[256];
    serial_hist(data, n, want);
    for (int t = 1; t <= 8; t++) {
        memset(got, 0xFF, sizeof got);
        int rc = parallel_histogram(data, n, t, got);
        if (rc != 0 || memcmp(want, got, sizeof want) != 0) {
            free(data);
            T_FAIL_("mismatch with %d threads (rc=%d)", t, rc);
        }
    }
    free(data);
}

TEST(histogram_tiny_input_more_threads_than_bytes)
{
    const uint8_t data[3] = {7, 7, 9};
    uint64_t h[256];
    CHECK_EQ(parallel_histogram(data, 3, 8, h), 0);
    CHECK_EQ(h[7], 2);
    CHECK_EQ(h[9], 1);
    CHECK_EQ(h[0], 0);
}

TEST(alternate_takes_turns)
{
    enum { N = 2001 };
    int out[N], who[N];
    for (int i = 0; i < N; i++)
        out[i] = who[i] = -1;
    CHECK_EQ(alternate(out, who, N), 0);
    for (int i = 0; i < N; i++) {
        if (out[i] != i || who[i] != i % 2)
            T_FAIL_("index %d: out=%d who=%d", i, out[i], who[i]);
    }
}

TEST(alternate_edge_sizes)
{
    int out[1] = {-1}, who[1] = {-1};
    CHECK_EQ(alternate(out, who, 0), 0);
    CHECK_EQ(alternate(out, who, 1), 0);
    CHECK_EQ(out[0], 0);
    CHECK_EQ(who[0], 0);
}
