#include "list.h"

void list_init(struct list_head *head)
{
    head->next = head->prev = head;
}

int list_empty(const struct list_head *head)
{
    return head->next == head;
}


void list_add(struct list_head *node, struct list_head *head)
{
    /* TODO: 4 pointer assignments. Draw it first. */
}

void list_add_tail(struct list_head *node, struct list_head *head)
{
    /* TODO */
}

void list_del(struct list_head *node)
{
    /* TODO: unlink, then point node at itself */
}

void list_move(struct list_head *node, struct list_head *head)
{
    /* TODO */
}

size_t list_count(const struct list_head *head)
{
    return 0; /* TODO */
}

/* ------------------------------ LRU cache ------------------------------ */

static size_t hash_u32(uint32_t k)
{
    /* Murmur3 finalizer: cheap and mixes all bits into the low bits we mask. */
    k ^= k >> 16;
    k *= 0x85EBCA6Bu;
    k ^= k >> 13;
    k *= 0xC2B2AE35u;
    k ^= k >> 16;
    return k;
}


int lru_init(struct lru_cache *c, struct lru_entry *entries, size_t capacity,
             struct list_head *buckets, size_t nbuckets)
{
    (void)hash_u32;
    /* TODO: validate, init lru/free/buckets, put every entry on `free` */
    c->capacity = 0;
    list_init(&c->lru);
    list_init(&c->free);
    return -1;
}

int lru_get(struct lru_cache *c, uint32_t key, uint32_t *value)
{
    return 0; /* TODO */
}

int lru_put(struct lru_cache *c, uint32_t key, uint32_t value, uint32_t *evicted_key)
{
    return 0; /* TODO: update-in-place, else take from free, else evict lru tail */
}

int lru_erase(struct lru_cache *c, uint32_t key)
{
    return 0; /* TODO */
}

size_t lru_size(const struct lru_cache *c)
{
    return 0; /* TODO (O(n) is fine here) */
}
