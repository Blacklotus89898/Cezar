/*
 * ex05_list_lru — Linux-kernel-style intrusive lists, and an LRU cache built on them.
 *
 * "Intrusive" means the link lives INSIDE your object:
 *
 *     struct route { uint32_t prefix; struct list_head link; };
 *
 * Given a pointer to `link`, container_of() recovers the enclosing `struct route`
 * by subtracting offsetof(struct route, link). Benefits: no separate node
 * allocation, one object can sit on several lists at once, O(1) unlink given
 * only the object. This is how the kernel, FRR, DPDK and most router code do it.
 *
 * The list is circular with a sentinel head: an empty list is a head whose
 * next and prev point to itself, so insert/delete never special-case NULL.
 */
#ifndef EX05_LIST_H
#define EX05_LIST_H

#include <stddef.h>
#include <stdint.h>

struct list_head {
    struct list_head *next, *prev;
};

#define container_of(ptr, type, member) \
    ((type *)((char *)(ptr) - offsetof(type, member)))

#define list_entry(ptr, type, member) container_of(ptr, type, member)

/* Iterate over entries. NOT safe if you delete `pos` inside the loop. */
#define list_for_each_entry(pos, head, type, member)                  \
    for (pos = list_entry((head)->next, type, member);                \
         &pos->member != (head);                                      \
         pos = list_entry(pos->member.next, type, member))

void list_init(struct list_head *head);
int list_empty(const struct list_head *head);

/* Insert right after head (stack / most-recent position). */
void list_add(struct list_head *node, struct list_head *head);

/* Insert right before head, i.e. at the tail (queue position). */
void list_add_tail(struct list_head *node, struct list_head *head);

/* Unlink node and re-init it so a double del is harmless. */
void list_del(struct list_head *node);

/* Unlink node and insert it at the front of head. */
void list_move(struct list_head *node, struct list_head *head);

size_t list_count(const struct list_head *head);

/* ------------------------------------------------------------------------ *
 * LRU cache: fixed capacity, uint32 key -> uint32 value, NO malloc after init.
 *
 * All entries live in a preallocated array. Lookups go through a chained hash
 * table (bucket array of list_heads); recency is tracked by `lru` (front = most
 * recently used). Unused entries sit on `free`. Every operation is O(1) average.
 * ------------------------------------------------------------------------ */

struct lru_entry {
    uint32_t key, value;
    struct list_head hash_link; /* in buckets[hash(key)] */
    struct list_head lru_link;  /* in lru or free */
};

struct lru_cache {
    struct lru_entry *entries;
    struct list_head *buckets;
    size_t capacity, nbuckets; /* nbuckets is a power of two */
    struct list_head lru, free;
    uint64_t hits, misses, evictions;
};

/* Caller supplies arrays: `entries` has `capacity` slots, `buckets` has `nbuckets`
 * (power of two) slots. Returns 0 or -1 on bad arguments. */
int lru_init(struct lru_cache *c, struct lru_entry *entries, size_t capacity,
             struct list_head *buckets, size_t nbuckets);

/* On hit: store value, mark most-recently-used, return 1. On miss: return 0. */
int lru_get(struct lru_cache *c, uint32_t key, uint32_t *value);

/* Insert or update; marks the key most-recently-used. When full, evicts the
 * least-recently-used entry and reports it through evicted_key (if non-NULL).
 * Returns 1 if something was evicted, else 0. */
int lru_put(struct lru_cache *c, uint32_t key, uint32_t value, uint32_t *evicted_key);

/* Remove key. Returns 1 if it was present. */
int lru_erase(struct lru_cache *c, uint32_t key);

size_t lru_size(const struct lru_cache *c);

#endif
