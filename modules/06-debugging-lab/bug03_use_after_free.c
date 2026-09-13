/*
 * bug03_use_after_free — a route counter occasionally reports garbage.
 *
 *   make MODE=asan lab && ./build/asan/lab/bug03_use_after_free
 *
 * Read ALL THREE stacks in the ASan report: where the bad access happened, where
 * the memory was freed, and where it was originally allocated.
 */
#include <stdio.h>
#include <stdlib.h>

struct route {
    unsigned prefix, len, hits;
};

struct table {
    struct route *routes;
    size_t n, cap;
};

static struct route *table_add(struct table *t, unsigned prefix, unsigned len)
{
    if (t->n == t->cap) {
        t->cap = t->cap ? t->cap * 2 : 2;
        t->routes = realloc(t->routes, t->cap * sizeof *t->routes); /* may MOVE the array */
    }
    t->routes[t->n] = (struct route){prefix, len, 0};
    return &t->routes[t->n++];
}

int main(void)
{
    struct table t = {0};
    struct route *def = table_add(&t, 0, 0); /* keep a handle to the default route */
    for (unsigned i = 1; i <= 10; i++) {
        table_add(&t, i << 24, 8);
        def = &t.routes[0]; /* re-derive after every insert: old pointers may be stale */
        def->hits++; /* every packet in this toy falls through to the default route */
    }
    printf("default route hits: %u (expected 10)\n", t.routes[0].hits);
    free(t.routes);
    return 0;
}
