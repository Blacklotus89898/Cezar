#include "alloc.h"

#include <stdalign.h>

static size_t align_up(size_t x, size_t a)
{
    return (x + a - 1) & ~(a - 1);
}

size_t pool_init(struct pool *p, void *mem, size_t mem_size, size_t block_size)
{
    /* TODO:
     *  1. effective block size: max(block_size, sizeof(void *)) rounded up to alignof(max_align_t)
     *  2. skip leading bytes so the first block is aligned
     *  3. thread every block onto free_list (store `next` inside the block)
     */
    (void)align_up;
    p->free_list = NULL;
    p->mem = NULL;
    p->mem_size = p->block_size = p->nblocks = p->nfree = 0;
    return 0;
}

void *pool_alloc(struct pool *p)
{
    return NULL; /* TODO: pop the free list */
}

void pool_free(struct pool *p, void *ptr)
{
    /* TODO: push onto the free list */
}

size_t pool_available(const struct pool *p)
{
    return p->nfree;
}

int pool_owns(const struct pool *p, const void *ptr)
{
    return 0; /* TODO: in range AND on a block boundary */
}

void arena_init(struct arena *a, void *mem, size_t size)
{
    a->base = mem;
    a->size = size;
    a->used = 0;
}

void *arena_alloc(struct arena *a, size_t size, size_t align)
{
    return NULL; /* TODO: align the absolute address; check bounds without overflow */
}

size_t arena_mark(const struct arena *a)
{
    return a->used;
}

void arena_release(struct arena *a, size_t mark)
{
    /* TODO */
}

void arena_reset(struct arena *a)
{
    /* TODO */
}
