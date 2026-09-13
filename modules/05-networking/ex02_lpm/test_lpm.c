#include "lpm.h"
#include "test.h"

#include <time.h>

#define IP(a, b, c, d) (((uint32_t)(a) << 24) | ((uint32_t)(b) << 16) | ((uint32_t)(c) << 8) | (uint32_t)(d))

TEST(empty_table_misses)
{
    struct rt *t = rt_create();
    uint32_t nh;
    CHECK(t != NULL);
    CHECK_EQ(rt_lookup(t, IP(1, 2, 3, 4), &nh, NULL), 0);
    rt_destroy(t);
}

TEST(longest_prefix_wins)
{
    struct rt *t = rt_create();
    uint32_t nh = 0;
    unsigned ml = 99;
    CHECK_EQ(rt_insert(t, 0, 0, 1), 1);               /* default route */
    CHECK_EQ(rt_insert(t, IP(10, 0, 0, 0), 8, 2), 1);
    CHECK_EQ(rt_insert(t, IP(10, 1, 0, 0), 16, 3), 1);
    CHECK_EQ(rt_insert(t, IP(10, 1, 2, 0), 24, 4), 1);
    CHECK_EQ(rt_insert(t, IP(10, 1, 2, 3), 32, 5), 1);

    CHECK_EQ(rt_lookup(t, IP(10, 1, 2, 3), &nh, &ml), 1);
    CHECK_EQ(nh, 5); CHECK_EQ(ml, 32);
    CHECK_EQ(rt_lookup(t, IP(10, 1, 2, 4), &nh, &ml), 1);
    CHECK_EQ(nh, 4); CHECK_EQ(ml, 24);
    CHECK_EQ(rt_lookup(t, IP(10, 1, 3, 1), &nh, &ml), 1);
    CHECK_EQ(nh, 3); CHECK_EQ(ml, 16);
    CHECK_EQ(rt_lookup(t, IP(10, 200, 0, 1), &nh, &ml), 1);
    CHECK_EQ(nh, 2); CHECK_EQ(ml, 8);
    CHECK_EQ(rt_lookup(t, IP(8, 8, 8, 8), &nh, &ml), 1);
    CHECK_EQ(nh, 1); CHECK_EQ(ml, 0);
    CHECK_EQ(t->routes, 5);
    rt_destroy(t);
}

TEST(insert_normalises_host_bits_and_replaces)
{
    struct rt *t = rt_create();
    uint32_t nh;
    CHECK_EQ(rt_insert(t, IP(172, 16, 99, 99), 12, 7), 1);
    CHECK_EQ(rt_insert(t, IP(172, 16, 0, 0), 12, 8), 0); /* same route → replace */
    CHECK_EQ(t->routes, 1);
    CHECK_EQ(rt_lookup(t, IP(172, 31, 255, 255), &nh, NULL), 1);
    CHECK_EQ(nh, 8);
    CHECK_EQ(rt_lookup(t, IP(172, 32, 0, 0), &nh, NULL), 0);
    CHECK_EQ(rt_insert(t, 0, 33, 1), -1);
    rt_destroy(t);
}

TEST(remove_falls_back_and_prunes)
{
    struct rt *t = rt_create();
    uint32_t nh;
    rt_insert(t, IP(192, 168, 0, 0), 16, 1);
    size_t nodes_16 = t->nodes;
    rt_insert(t, IP(192, 168, 10, 0), 24, 2);
    rt_insert(t, IP(192, 168, 10, 128), 25, 3);
    CHECK_EQ(rt_remove(t, IP(192, 168, 10, 0), 24), 1);
    CHECK_EQ(rt_remove(t, IP(192, 168, 10, 0), 24), 0);
    CHECK_EQ(rt_remove(t, IP(192, 168, 10, 0), 23), 0);
    CHECK_EQ(rt_lookup(t, IP(192, 168, 10, 5), &nh, NULL), 1);
    CHECK_EQ(nh, 1);
    CHECK_EQ(rt_lookup(t, IP(192, 168, 10, 200), &nh, NULL), 1);
    CHECK_EQ(nh, 3);
    CHECK_EQ(rt_remove(t, IP(192, 168, 10, 128), 25), 1);
    CHECK_EQ(t->nodes, nodes_16); /* the /24 and /25 branch is gone */
    CHECK_EQ(rt_remove(t, IP(192, 168, 0, 0), 16), 1);
    CHECK_EQ(t->nodes, 1);        /* only the root remains */
    CHECK_EQ(t->routes, 0);
    rt_destroy(t);
}

/* ---- randomized comparison against a brute-force linear table ---- */

struct lin_route { uint32_t prefix; unsigned len; uint32_t nh; int live; };

static uint32_t mask_of(unsigned len)
{
    return len == 0 ? 0 : 0xFFFFFFFFu << (32 - len);
}

static int lin_lookup(const struct lin_route *r, int n, uint32_t addr, uint32_t *nh)
{
    int best = -1;
    for (int i = 0; i < n; i++) {
        if (r[i].live && (addr & mask_of(r[i].len)) == r[i].prefix &&
            (best < 0 || r[i].len > r[best].len))
            best = i;
    }
    if (best >= 0)
        *nh = r[best].nh;
    return best >= 0;
}

static uint32_t rng(uint64_t *s)
{
    *s = *s * 6364136223846793005ull + 1442695040888963407ull;
    return (uint32_t)(*s >> 32);
}

TEST(randomized_against_linear_scan)
{
    enum { N = 3000 };
    static struct lin_route lin[N];
    struct rt *t = rt_create();
    uint64_t seed = 42;
    int n = 0;
    for (int i = 0; i < N; i++) {
        /* cluster prefixes under a few /8s so they overlap a lot */
        uint32_t p = (rng(&seed) & 0x00FFFFFF) | ((10u + rng(&seed) % 4) << 24);
        unsigned len = 8 + rng(&seed) % 25;
        p &= mask_of(len);
        uint32_t nh = rng(&seed);
        int dup = -1;
        for (int j = 0; j < n; j++)
            if (lin[j].live && lin[j].prefix == p && lin[j].len == len)
                dup = j;
        CHECK_EQ(rt_insert(t, p, len, nh), dup < 0 ? 1 : 0);
        if (dup >= 0)
            lin[dup].nh = nh;
        else
            lin[n++] = (struct lin_route){p, len, nh, 1};
    }
    for (int i = 0; i < n; i += 3) { /* remove a third */
        CHECK_EQ(rt_remove(t, lin[i].prefix, lin[i].len), 1);
        lin[i].live = 0;
    }
    int mismatches = 0;
    for (int q = 0; q < 50000; q++) {
        uint32_t addr = (rng(&seed) & 0x00FFFFFF) | ((10u + rng(&seed) % 5) << 24);
        uint32_t a = 0, b = 0;
        int ha = rt_lookup(t, addr, &a, NULL), hb = lin_lookup(lin, n, addr, &b);
        if (ha != hb || (ha && a != b))
            mismatches++;
    }
    CHECK_EQ(mismatches, 0);
    for (int i = 0; i < n; i++)
        if (lin[i].live)
            rt_remove(t, lin[i].prefix, lin[i].len);
    CHECK_EQ(t->routes, 0);
    CHECK_EQ(t->nodes, 1);
    rt_destroy(t);
}

TEST(lookup_speed)
{
    struct rt *t = rt_create();
    uint64_t seed = 7;
    for (int i = 0; i < 100000; i++) {
        unsigned len = 16 + rng(&seed) % 9;
        rt_insert(t, rng(&seed) & mask_of(len), len, (uint32_t)i);
    }
    uint32_t nh;
    long hits = 0;
    struct timespec a, b;
    clock_gettime(CLOCK_MONOTONIC, &a);
    for (int i = 0; i < 1000000; i++)
        hits += rt_lookup(t, rng(&seed), &nh, NULL);
    clock_gettime(CLOCK_MONOTONIC, &b);
    double secs = (double)(b.tv_sec - a.tv_sec) + (double)(b.tv_nsec - a.tv_nsec) / 1e9;
    printf("    100k routes, %zu nodes, %.1f M lookups/s, %ld hits (try MODE=release)\n",
           t->nodes, 1.0 / secs, hits);
    CHECK(t->nodes > 100000);
    rt_destroy(t);
}
