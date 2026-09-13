/*
 * perf09_cache — profiling lab (not a bug hunt). Same work, very different speed.
 *
 *   make MODE=release lab && ./build/release/lab/perf09_cache
 *   valgrind --tool=cachegrind --cache-sim=yes ./build/release/lab/perf09_cache small
 *   cg_annotate cachegrind.out.<pid>
 *   valgrind --tool=callgrind ./build/debug/lab/perf09_cache small && callgrind_annotate callgrind.out.<pid>
 *
 * Questions to answer (with numbers from the tools, not guesses):
 *   1. Why is column-major traversal slower than row-major for the same 2D array?
 *   2. Flow table as array-of-structs vs struct-of-arrays: which is faster for
 *      "sum the byte counters", and what does cachegrind's D1/LL miss rate say?
 *   3. Why does the linked list lose to the array even though both are O(n)?
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static double now(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

/* A realistic "fat" flow record: we only need `bytes` for the query. */
struct flow_aos {
    uint32_t src, dst;
    uint16_t sport, dport;
    uint8_t proto, tos, flags, pad;
    uint64_t packets, bytes, first_seen, last_seen;
    char ifname[24];
};

struct flows_soa {
    uint64_t *bytes; /* hot field in its own dense array */
    struct flow_aos *cold;
};

struct node {
    uint64_t bytes;
    struct node *next;
    char payload[48];
};

int main(int argc, char **argv)
{
    int small = argc > 1 && strcmp(argv[1], "small") == 0;
    size_t N = small ? 2000 : 4000;            /* matrix side */
    size_t F = small ? 200000 : 4000000;       /* flows */

    uint32_t *m = malloc(N * N * sizeof *m);
    for (size_t i = 0; i < N * N; i++)
        m[i] = (uint32_t)i;
    uint64_t s = 0;
    double t0 = now();
    for (size_t r = 0; r < N; r++)
        for (size_t c = 0; c < N; c++)
            s += m[r * N + c];
    double row = now() - t0;
    t0 = now();
    for (size_t c = 0; c < N; c++)
        for (size_t r = 0; r < N; r++)
            s += m[r * N + c];
    double col = now() - t0;
    printf("matrix %zux%zu   row-major %.3fs   column-major %.3fs   (sum %llu)\n", N, N, row, col,
           (unsigned long long)s);
    free(m);

    struct flow_aos *aos = calloc(F, sizeof *aos);
    struct flows_soa soa = {calloc(F, sizeof(uint64_t)), aos};
    for (size_t i = 0; i < F; i++)
        aos[i].bytes = soa.bytes[i] = i & 0xFFFF;
    t0 = now();
    s = 0;
    for (size_t i = 0; i < F; i++)
        s += aos[i].bytes;
    double t_aos = now() - t0;
    t0 = now();
    s = 0;
    for (size_t i = 0; i < F; i++)
        s += soa.bytes[i];
    double t_soa = now() - t0;
    printf("flows %zu        AoS %.3fs   SoA %.3fs   (record %zu bytes vs 8)\n", F, t_aos, t_soa,
           sizeof(struct flow_aos));

    /* Build a list whose nodes are scattered in memory (like a long-running daemon's heap). */
    struct node **nodes = malloc(F * sizeof *nodes);
    for (size_t i = 0; i < F; i++)
        nodes[i] = malloc(sizeof(struct node));
    for (size_t i = F - 1; i > 0; i--) { /* shuffle link order */
        size_t j = (size_t)rand() % (i + 1);
        struct node *tmp = nodes[i];
        nodes[i] = nodes[j];
        nodes[j] = tmp;
    }
    for (size_t i = 0; i < F; i++) {
        nodes[i]->bytes = i & 0xFFFF;
        nodes[i]->next = i + 1 < F ? nodes[i + 1] : NULL;
    }
    t0 = now();
    s = 0;
    for (struct node *n = nodes[0]; n; n = n->next)
        s += n->bytes;
    double t_list = now() - t0;
    printf("list %zu         linked list %.3fs vs dense array %.3fs\n", F, t_list, t_soa);

    for (size_t i = 0; i < F; i++)
        free(nodes[i]);
    free(nodes);
    free(soa.bytes);
    free(aos);
    return 0;
}
