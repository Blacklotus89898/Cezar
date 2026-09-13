#include "list.h"
#include "test.h"

struct item {
    int id;
    struct list_head link;
};

TEST(container_of_recovers_parent)
{
    struct item it = {.id = 42};
    struct list_head *l = &it.link;
    CHECK(container_of(l, struct item, link) == &it);
    CHECK_EQ(list_entry(l, struct item, link)->id, 42);
}

TEST(add_and_add_tail_order)
{
    struct list_head head;
    struct item a = {.id = 1}, b = {.id = 2}, c = {.id = 3};
    list_init(&head);
    CHECK(list_empty(&head));
    list_add_tail(&a.link, &head);
    list_add_tail(&b.link, &head);
    list_add(&c.link, &head); /* front */
    CHECK_EQ(list_count(&head), 3);
    int order[3], i = 0;
    struct item *pos;
    list_for_each_entry(pos, &head, struct item, link) {
        if (i < 3)
            order[i] = pos->id;
        i++;
    }
    CHECK_EQ(i, 3);
    CHECK_EQ(order[0], 3);
    CHECK_EQ(order[1], 1);
    CHECK_EQ(order[2], 2);
    CHECK(head.prev == &b.link); /* back pointers are consistent */
}

TEST(del_and_move)
{
    struct list_head head, other;
    struct item a = {.id = 1}, b = {.id = 2}, c = {.id = 3};
    list_init(&head);
    list_init(&other);
    list_add_tail(&a.link, &head);
    list_add_tail(&b.link, &head);
    list_add_tail(&c.link, &head);
    list_del(&b.link);
    CHECK_EQ(list_count(&head), 2);
    CHECK(a.link.next == &c.link && c.link.prev == &a.link);
    CHECK(b.link.next == &b.link); /* re-initialised */
    list_del(&b.link);             /* double delete is harmless */
    list_move(&c.link, &other);
    CHECK_EQ(list_count(&head), 1);
    CHECK_EQ(list_count(&other), 1);
    list_del(&a.link);
    CHECK(list_empty(&head));
}

#define CAP 4
#define NB 8

static int setup(struct lru_cache *c, struct lru_entry *e, struct list_head *b)
{
    return lru_init(c, e, CAP, b, NB);
}

TEST(lru_init_validates)
{
    struct lru_cache c;
    struct lru_entry e[CAP];
    struct list_head b[NB];
    CHECK_EQ(lru_init(&c, e, CAP, b, 6), -1);
    CHECK_EQ(lru_init(&c, e, 0, b, NB), -1);
    CHECK_EQ(setup(&c, e, b), 0);
    CHECK_EQ(lru_size(&c), 0);
}

TEST(lru_get_put_update)
{
    struct lru_cache c;
    struct lru_entry e[CAP];
    struct list_head b[NB];
    uint32_t v = 0;
    CHECK_EQ(setup(&c, e, b), 0);
    CHECK_EQ(lru_get(&c, 7, &v), 0);
    CHECK_EQ(lru_put(&c, 7, 700, NULL), 0);
    CHECK_EQ(lru_get(&c, 7, &v), 1);
    CHECK_EQ(v, 700);
    CHECK_EQ(lru_put(&c, 7, 701, NULL), 0); /* update, not a new entry */
    CHECK_EQ(lru_size(&c), 1);
    CHECK_EQ(lru_get(&c, 7, &v), 1);
    CHECK_EQ(v, 701);
    CHECK_EQ(c.hits, 2);
    CHECK_EQ(c.misses, 1);
}

TEST(lru_evicts_least_recently_used)
{
    struct lru_cache c;
    struct lru_entry e[CAP];
    struct list_head b[NB];
    uint32_t v, ev = 0;
    CHECK_EQ(setup(&c, e, b), 0);
    for (uint32_t k = 1; k <= 4; k++)
        CHECK_EQ(lru_put(&c, k, k * 10, &ev), 0);
    CHECK_EQ(lru_get(&c, 1, &v), 1); /* 1 is now most recent; LRU order: 2,3,4,1 */
    CHECK_EQ(lru_put(&c, 5, 50, &ev), 1);
    CHECK_EQ(ev, 2);
    CHECK_EQ(lru_get(&c, 2, &v), 0);
    lru_put(&c, 3, 33, NULL);         /* touch 3 via update. order: 4,1,5,3 */
    CHECK_EQ(lru_put(&c, 6, 60, &ev), 1);
    CHECK_EQ(ev, 4);
    CHECK_EQ(lru_size(&c), 4);
    CHECK_EQ(c.evictions, 2);
}

TEST(lru_erase_frees_slot)
{
    struct lru_cache c;
    struct lru_entry e[CAP];
    struct list_head b[NB];
    uint32_t v, ev = 999;
    CHECK_EQ(setup(&c, e, b), 0);
    for (uint32_t k = 1; k <= 4; k++)
        lru_put(&c, k, k, NULL);
    CHECK_EQ(lru_erase(&c, 3), 1);
    CHECK_EQ(lru_erase(&c, 3), 0);
    CHECK_EQ(lru_size(&c), 3);
    CHECK_EQ(lru_put(&c, 9, 9, &ev), 0); /* fits in freed slot: no eviction */
    CHECK_EQ(ev, 999);
    CHECK_EQ(lru_get(&c, 1, &v), 1);
    CHECK_EQ(lru_get(&c, 9, &v), 1);
}

TEST(lru_stress_against_model)
{
    enum { C = 64, B = 128, KEYS = 200 };
    static struct lru_entry e[C];
    static struct list_head b[B];
    struct lru_cache c;
    uint64_t stamp[KEYS] = {0}; /* model: last-use time per key, 0 = absent */
    uint32_t val[KEYS];
    uint64_t now = 0;
    CHECK_EQ(lru_init(&c, e, C, b, B), 0);
    uint32_t seed = 99;
    for (int i = 0; i < 50000; i++) {
        seed = seed * 1664525u + 1013904223u;
        uint32_t k = (seed >> 8) % KEYS, v;
        now++;
        if (seed & 1) {
            size_t present = 0;
            uint32_t lru_k = 0;
            uint64_t oldest = UINT64_MAX;
            for (uint32_t j = 0; j < KEYS; j++) {
                if (stamp[j]) {
                    present++;
                    if (stamp[j] < oldest) { oldest = stamp[j]; lru_k = j; }
                }
            }
            uint32_t ev;
            int did = lru_put(&c, k, i, &ev);
            if (!stamp[k] && present == C) {
                CHECK_EQ(did, 1);
                CHECK_EQ(ev, lru_k);
                stamp[lru_k] = 0;
            } else {
                CHECK_EQ(did, 0);
            }
            stamp[k] = now;
            val[k] = (uint32_t)i;
        } else {
            int hit = lru_get(&c, k, &v);
            CHECK_EQ(hit, stamp[k] != 0);
            if (hit) {
                CHECK_EQ(v, val[k]);
                stamp[k] = now;
            }
        }
    }
}
