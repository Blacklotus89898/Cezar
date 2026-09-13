#include "alloc.h"

#include <stdalign.h>

static size_t align_up(size_t x, size_t a)
{
    return (x + a - 1) & ~(a - 1);
}

size_t pool_init(struct pool *p, void *mem, size_t mem_size, size_t block_size)
{
    const size_t A = alignof(max_align_t);
    size_t bs = block_size < sizeof(void *) ? sizeof(void *) : block_size;
    bs = align_up(bs, A);

    uintptr_t start = (uintptr_t)mem;
    size_t skip = align_up(start, A) - start;
    size_t usable = mem_size > skip ? mem_size - skip : 0;

    p->mem = (uint8_t *)mem + skip;
    p->mem_size = usable;
    p->block_size = bs;
    p->nblocks = usable / bs;
    p->nfree = p->nblocks;
    p->free_list = NULL;

    /* Thread blocks back-to-front so the first alloc returns the lowest address
     * (nicer for debugging; not required). Each free block stores `next`. */
    for (size_t i = p->nblocks; i-- > 0;) {
        void **blk = (void **)(void *)(p->mem + i * bs);
        *blk = p->free_list;
        p->free_list = blk;
    }
    return p->nblocks;
}

void *pool_alloc(struct pool *p)
{
    void **blk = p->free_list;
    if (!blk)
        return NULL;
    p->free_list = *blk;
    p->nfree--;
    return blk;
}

void pool_free(struct pool *p, void *ptr)
{
    if (!ptr)
        return;
    void **blk = ptr;
    *blk = p->free_list;
    p->free_list = blk;
    p->nfree++;
}

size_t pool_available(const struct pool *p)
{
    return p->nfree;
}

int pool_owns(const struct pool *p, const void *ptr)
{
    uintptr_t a = (uintptr_t)ptr, lo = (uintptr_t)p->mem;
    if (a < lo || a >= lo + p->nblocks * p->block_size)
        return 0;
    return (a - lo) % p->block_size == 0;
}

void arena_init(struct arena *a, void *mem, size_t size)
{
    a->base = mem;
    a->size = size;
    a->used = 0;
}

void *arena_alloc(struct arena *a, size_t size, size_t align)
{
    /* Align the ABSOLUTE address, not the offset — base may be misaligned. */
    uintptr_t cur = (uintptr_t)a->base + a->used;
    uintptr_t aligned = align_up(cur, align);
    size_t off = (size_t)(aligned - (uintptr_t)a->base);
    if (off > a->size || size > a->size - off) /* written to avoid overflow */
        return NULL;
    a->used = off + size;
    return a->base + off;
}

size_t arena_mark(const struct arena *a)
{
    return a->used;
}

void arena_release(struct arena *a, size_t mark)
{
    if (mark <= a->used)
        a->used = mark;
}

void arena_reset(struct arena *a)
{
    a->used = 0;
}
