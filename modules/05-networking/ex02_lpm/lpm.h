/*
 * ex02_lpm — an IPv4 routing table with longest-prefix-match lookup.
 *
 * Forwarding rule: among all routes whose prefix covers the destination, use the
 * one with the LONGEST prefix. 10.1.2.3 matches 0.0.0.0/0, 10.0.0.0/8 and
 * 10.1.0.0/16 → the /16 wins.
 *
 * Data structure: a binary trie (one level per bit, MSB first). Walk down the
 * destination's bits, remembering the last node that carried a route. Lookup is
 * O(32) regardless of table size. Real routers compress this (Patricia/radix
 * tries, Tree Bitmap, DIR-24-8 in DPDK, Poptrie) or push it into TCAM — know the
 * names and the trade-offs, implement the simple one.
 *
 * Details that separate good answers from great ones:
 *   - Normalise prefixes on insert: 10.1.2.3/8 IS 10.0.0.0/8 (mask the host bits).
 *   - Removing a route must prune trie nodes that no longer lead anywhere.
 *   - prefix_len 0 is the default route; beware `x << 32`.
 */
#ifndef EX02_LPM_H
#define EX02_LPM_H

#include <stddef.h>
#include <stdint.h>

struct rt_node {
    struct rt_node *child[2];
    int has_route;
    uint32_t nexthop;
};

struct rt {
    struct rt_node *root; /* always allocated by rt_create */
    size_t routes;
    size_t nodes; /* live trie nodes including root */
};

struct rt *rt_create(void);
void rt_destroy(struct rt *t);

/* Insert or replace. Returns 1 if new, 0 if an existing route was replaced,
 * -1 on bad length (> 32) or allocation failure. */
int rt_insert(struct rt *t, uint32_t prefix, unsigned len, uint32_t nexthop);

/* Returns 1 if removed, 0 if no such route. Prunes empty branches. */
int rt_remove(struct rt *t, uint32_t prefix, unsigned len);

/* Longest-prefix match. Returns 1 and fills nexthop (and matched_len if non-NULL),
 * or 0 if no route covers addr. */
int rt_lookup(const struct rt *t, uint32_t addr, uint32_t *nexthop, unsigned *matched_len);

#endif
