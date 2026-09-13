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

static void free_subtree(struct rt_node *n)
{
    if (!n)
        return;
    free_subtree(n->child[0]); /* depth <= 33, recursion is fine */
    free_subtree(n->child[1]);
    free(n);
}

void rt_destroy(struct rt *t)
{
    if (!t)
        return;
    free_subtree(t->root);
    free(t);
}

int rt_insert(struct rt *t, uint32_t prefix, unsigned len, uint32_t nexthop)
{
    if (len > 32)
        return -1;
    struct rt_node *n = t->root;
    for (unsigned i = 0; i < len; i++) {
        unsigned b = bit_at(prefix, i); /* bits past len are never looked at: implicit masking */
        if (!n->child[b]) {
            n->child[b] = calloc(1, sizeof *n);
            if (!n->child[b])
                return -1;
            t->nodes++;
        }
        n = n->child[b];
    }
    int is_new = !n->has_route;
    n->has_route = 1;
    n->nexthop = nexthop;
    t->routes += (size_t)is_new;
    return is_new;
}

int rt_remove(struct rt *t, uint32_t prefix, unsigned len)
{
    if (len > 32)
        return 0;
    struct rt_node *path[33];
    struct rt_node *n = t->root;
    path[0] = n;
    for (unsigned i = 0; i < len; i++) {
        n = n->child[bit_at(prefix, i)];
        if (!n)
            return 0;
        path[i + 1] = n;
    }
    if (!n->has_route)
        return 0;
    n->has_route = 0;
    t->routes--;
    /* Prune upward: a non-root node with no route and no children is dead weight. */
    for (unsigned depth = len; depth > 0; depth--) {
        struct rt_node *cur = path[depth];
        if (cur->has_route || cur->child[0] || cur->child[1])
            break;
        path[depth - 1]->child[bit_at(prefix, depth - 1)] = NULL;
        free(cur);
        t->nodes--;
    }
    return 1;
}

int rt_lookup(const struct rt *t, uint32_t addr, uint32_t *nexthop, unsigned *matched_len)
{
    const struct rt_node *n = t->root, *best = NULL;
    unsigned best_len = 0, depth = 0;
    while (n) {
        if (n->has_route) {
            best = n;
            best_len = depth;
        }
        if (depth == 32)
            break;
        n = n->child[bit_at(addr, depth)];
        depth++;
    }
    if (!best)
        return 0;
    *nexthop = best->nexthop;
    if (matched_len)
        *matched_len = best_len;
    return 1;
}
