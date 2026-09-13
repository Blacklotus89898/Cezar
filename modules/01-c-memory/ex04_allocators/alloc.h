/*
 * ex04_allocators — two allocators every embedded/networking codebase has.
 *
 * 1) POOL (fixed-size blocks). O(1) alloc/free, zero fragmentation, no headers.
 *    Free blocks form a singly-linked "free list" whose `next` pointer is stored
 *    INSIDE the free block itself — so a block must be >= sizeof(void *).
 *    Used for: packet buffers (DPDK rte_mempool, Linux slab caches), timers, flows.
 *
 * 2) ARENA (bump pointer). Allocation is `ptr += size` (after alignment);
 *    individual frees are impossible, you reset the whole arena at once.
 *    Used for: per-packet / per-request scratch memory, parsers, compilers.
 *
 * Both manage caller-provided memory; neither calls malloc.
 *
 * Alignment: the address returned must be a multiple of the requested alignment.
 * Rounding up x to a power-of-two a:   (x + a - 1) & ~(a - 1)
 */
#ifndef EX04_ALLOC_H
#define EX04_ALLOC_H

#include <stddef.h>
#include <stdint.h>

/* ---------------- pool ---------------- */

struct pool {
    void *free_list;    /* head of the intrusive free list */
    size_t block_size;  /* after rounding */
    size_t nblocks;
    size_t nfree;
    uint8_t *mem;
    size_t mem_size;
};

/* Carve `mem` into blocks of at least `block_size` bytes. The effective block size
 * is rounded up to be >= sizeof(void *) and a multiple of alignof(max_align_t).
 * `mem` itself may be misaligned: skip leading bytes to the first aligned address.
 * Returns the number of blocks (0 if none fit). */
size_t pool_init(struct pool *p, void *mem, size_t mem_size, size_t block_size);

/* O(1). NULL when exhausted. Returned memory is max_align_t-aligned. */
void *pool_alloc(struct pool *p);

/* O(1). ptr must come from this pool (NULL is a no-op). */
void pool_free(struct pool *p, void *ptr);

size_t pool_available(const struct pool *p);

/* 1 if ptr is the start of a block inside this pool, else 0. (Defensive check
 * real pools use in debug builds to catch freeing a foreign pointer.) */
int pool_owns(const struct pool *p, const void *ptr);

/* ---------------- arena ---------------- */

struct arena {
    uint8_t *base;
    size_t size;
    size_t used;
};

void arena_init(struct arena *a, void *mem, size_t size);

/* align must be a power of two. Returns NULL (and changes nothing) if it doesn't fit. */
void *arena_alloc(struct arena *a, size_t size, size_t align);

/* Save/restore points let you free "everything since" in O(1). */
size_t arena_mark(const struct arena *a);
void arena_release(struct arena *a, size_t mark);
void arena_reset(struct arena *a);

#endif
