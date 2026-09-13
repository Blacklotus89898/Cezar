#include "list.h"

void list_init(struct list_head *head)
{
    head->next = head->prev = head;
}

int list_empty(const struct list_head *head)
{
    return head->next == head;
}

/* Link `node` between two known-adjacent nodes. All inserts reduce to this. */
static void list_insert_between(struct list_head *node, struct list_head *prev, struct list_head *next)
{
    node->prev = prev;
    node->next = next;
    prev->next = node;
    next->prev = node;
}

void list_add(struct list_head *node, struct list_head *head)
{
    list_insert_between(node, head, head->next);
}

void list_add_tail(struct list_head *node, struct list_head *head)
{
    list_insert_between(node, head->prev, head);
}

void list_del(struct list_head *node)
{
    node->prev->next = node->next;
    node->next->prev = node->prev;
    list_init(node);
}

void list_move(struct list_head *node, struct list_head *head)
{
    list_del(node);
    list_add(node, head);
}

size_t list_count(const struct list_head *head)
{
    size_t n = 0;
    for (const struct list_head *p = head->next; p != head; p = p->next)
        n++;
    return n;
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

static struct lru_entry *lru_find(struct lru_cache *c, uint32_t key)
{
    struct list_head *bucket = &c->buckets[hash_u32(key) & (c->nbuckets - 1)];
    struct lru_entry *e;
    list_for_each_entry(e, bucket, struct lru_entry, hash_link) {
        if (e->key == key)
            return e;
    }
    return NULL;
}

int lru_init(struct lru_cache *c, struct lru_entry *entries, size_t capacity,
             struct list_head *buckets, size_t nbuckets)
{
    if (capacity == 0 || nbuckets == 0 || (nbuckets & (nbuckets - 1)))
        return -1;
    c->entries = entries;
    c->buckets = buckets;
    c->capacity = capacity;
    c->nbuckets = nbuckets;
    c->hits = c->misses = c->evictions = 0;
    list_init(&c->lru);
    list_init(&c->free);
    for (size_t i = 0; i < nbuckets; i++)
        list_init(&buckets[i]);
    for (size_t i = 0; i < capacity; i++) {
        list_init(&entries[i].hash_link);
        list_add_tail(&entries[i].lru_link, &c->free);
    }
    return 0;
}

int lru_get(struct lru_cache *c, uint32_t key, uint32_t *value)
{
    struct lru_entry *e = lru_find(c, key);
    if (!e) {
        c->misses++;
        return 0;
    }
    c->hits++;
    list_move(&e->lru_link, &c->lru);
    *value = e->value;
    return 1;
}

int lru_put(struct lru_cache *c, uint32_t key, uint32_t value, uint32_t *evicted_key)
{
    struct lru_entry *e = lru_find(c, key);
    int evicted = 0;
    if (e) {
        e->value = value;
        list_move(&e->lru_link, &c->lru);
        return 0;
    }
    if (!list_empty(&c->free)) {
        e = list_entry(c->free.next, struct lru_entry, lru_link);
    } else {
        e = list_entry(c->lru.prev, struct lru_entry, lru_link); /* tail = LRU */
        list_del(&e->hash_link);
        if (evicted_key)
            *evicted_key = e->key;
        c->evictions++;
        evicted = 1;
    }
    e->key = key;
    e->value = value;
    list_move(&e->lru_link, &c->lru);
    list_add(&e->hash_link, &c->buckets[hash_u32(key) & (c->nbuckets - 1)]);
    return evicted;
}

int lru_erase(struct lru_cache *c, uint32_t key)
{
    struct lru_entry *e = lru_find(c, key);
    if (!e)
        return 0;
    list_del(&e->hash_link);
    list_move(&e->lru_link, &c->free);
    return 1;
}

size_t lru_size(const struct lru_cache *c)
{
    return c->capacity - list_count(&c->free);
}
