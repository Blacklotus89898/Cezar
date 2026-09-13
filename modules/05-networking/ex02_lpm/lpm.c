#include "lpm.h"

#include <stdlib.h>

/* Bit i of addr counting from the MSB (i = 0 is the top bit). */
static unsigned bit_at(uint32_t addr, unsigned i)
{
    return (addr >> (31 - i)) & 1u;
}

struct rt *rt_create(void)
{
    struct rt *t = calloc(1, sizeof *t);
    if (!t)
        return NULL;
    t->root = calloc(1, sizeof *t->root);
    if (!t->root) {
        free(t);
        return NULL;
    }
    t->nodes = 1;
    return t;
}


void rt_destroy(struct rt *t)
{
    if (!t)
        return;
    free(t->root); /* TODO: this leaks every other node — free the whole trie */
    free(t);
}

int rt_insert(struct rt *t, uint32_t prefix, unsigned len, uint32_t nexthop)
{
    (void)bit_at;
    (void)prefix;
    (void)len;
    (void)nexthop;
    return -1; /* TODO: walk/create nodes for the first len bits */
}

int rt_remove(struct rt *t, uint32_t prefix, unsigned len)
{
    (void)prefix;
    (void)len;
    return 0; /* TODO: find, clear, then prune childless route-less nodes bottom-up */
}

int rt_lookup(const struct rt *t, uint32_t addr, uint32_t *nexthop, unsigned *matched_len)
{
    (void)addr;
    (void)nexthop;
    (void)matched_len;
    return 0; /* TODO: descend, remembering the deepest node with a route */
}
