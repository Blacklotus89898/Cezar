#include "alloc.h"
#include "test.h"

#include <stdalign.h>

#define MAXA alignof(max_align_t)

TEST(pool_basic)
{
    static uint8_t mem[1024];
    struct pool p;
    size_t n = pool_init(&p, mem, sizeof mem, 32);
    CHECK(n > 0);
    CHECK_EQ(pool_available(&p), n);
    void *a = pool_alloc(&p), *b = pool_alloc(&p);
    CHECK(a && b && a != b);
    CHECK_EQ((uintptr_t)a % MAXA, 0);
    CHECK_EQ(pool_available(&p), n - 2);
    memset(a, 0xAA, 32); /* the whole block is usable */
    pool_free(&p, a);
    CHECK_EQ(pool_available(&p), n - 1);
    CHECK(pool_alloc(&p) == a); /* LIFO reuse: cache-hot */
}

TEST(pool_exhaustion_and_uniqueness)
{
    static uint8_t mem[64 * 16];
    struct pool p;
    size_t n = pool_init(&p, mem, sizeof mem, 64);
    CHECK_EQ(n, 16);
    void *ptrs[16];
    for (size_t i = 0; i < n; i++) {
        ptrs[i] = pool_alloc(&p);
        CHECK(ptrs[i] != NULL);
        CHECK(pool_owns(&p, ptrs[i]));
        for (size_t j = 0; j < i; j++)
            CHECK(ptrs[i] != ptrs[j]);
        memset(ptrs[i], (int)i, 64);
    }
    CHECK(pool_alloc(&p) == NULL);
    for (size_t i = 0; i < n; i++) /* no block overlapped another */
        CHECK_EQ(((uint8_t *)ptrs[i])[63], i);
    for (size_t i = 0; i < n; i++)
        pool_free(&p, ptrs[i]);
    CHECK_EQ(pool_available(&p), 16);
    pool_free(&p, NULL);
    CHECK_EQ(pool_available(&p), 16);
}

TEST(pool_tiny_blocks_round_up)
{
    static uint8_t mem[256];
    struct pool p;
    pool_init(&p, mem, sizeof mem, 1);
    CHECK(p.block_size >= sizeof(void *));
    CHECK_EQ(p.block_size % MAXA, 0);
}

TEST(pool_misaligned_region)
{
    static uint8_t mem[512];
    struct pool p;
    uint8_t *start = mem + 1; /* definitely not max_align_t-aligned */
    size_t n = pool_init(&p, start, sizeof mem - 1, 16);
    CHECK(n > 0);
    void *blk = pool_alloc(&p);
    CHECK_EQ((uintptr_t)blk % MAXA, 0);
    CHECK((uint8_t *)blk >= start);
    CHECK((uint8_t *)blk + p.block_size <= mem + sizeof mem);
}

TEST(pool_owns_rejects_foreign_and_interior)
{
    static uint8_t mem[256];
    struct pool p;
    pool_init(&p, mem, sizeof mem, 32);
    uint8_t *blk = pool_alloc(&p);
    int local;
    CHECK_EQ(pool_owns(&p, blk), 1);
    CHECK_EQ(pool_owns(&p, blk + 1), 0);
    CHECK_EQ(pool_owns(&p, &local), 0);
}

TEST(arena_alignment)
{
    static uint8_t mem[256];
    struct arena a;
    arena_init(&a, mem + 1, sizeof mem - 1); /* misaligned base on purpose */
    uint8_t *c = arena_alloc(&a, 1, 1);
    CHECK(c == mem + 1);
    uint32_t *u = arena_alloc(&a, sizeof *u, alignof(uint32_t));
    CHECK(u != NULL);
    CHECK_EQ((uintptr_t)u % alignof(uint32_t), 0);
    double *d = arena_alloc(&a, sizeof *d, 16);
    CHECK_EQ((uintptr_t)d % 16, 0);
    CHECK((uint8_t *)d >= (uint8_t *)u + sizeof *u);
}

TEST(arena_exhaustion_is_atomic)
{
    static uint8_t mem[64];
    struct arena a;
    arena_init(&a, mem, sizeof mem);
    CHECK(arena_alloc(&a, 60, 1) != NULL);
    size_t used = a.used;
    CHECK(arena_alloc(&a, 8, 1) == NULL);
    CHECK_EQ(a.used, used); /* failed alloc changed nothing */
    CHECK(arena_alloc(&a, (size_t)-1, 1) == NULL); /* overflow trap */
    CHECK(arena_alloc(&a, 4, 1) != NULL);
    CHECK(arena_alloc(&a, 1, 1) == NULL);
}

TEST(arena_mark_release_reset)
{
    static uint8_t mem[128];
    struct arena a;
    arena_init(&a, mem, sizeof mem);
    arena_alloc(&a, 10, 1);
    size_t m = arena_mark(&a);
    void *x = arena_alloc(&a, 50, 1);
    CHECK(x != NULL);
    arena_release(&a, m);
    CHECK_EQ(a.used, m);
    CHECK(arena_alloc(&a, 50, 1) == x); /* same memory handed out again */
    arena_reset(&a);
    CHECK_EQ(a.used, 0);
    CHECK(arena_alloc(&a, 128, 1) == (void *)mem);
}
