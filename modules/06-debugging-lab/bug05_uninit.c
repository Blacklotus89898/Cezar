/*
 * bug05_uninit — a link is sometimes reported "up" when it's down, and the result
 * changes between -O0 and -O2 builds.
 *
 *   make lab && valgrind --track-origins=yes ./build/debug/lab/bug05_uninit
 *   make MODE=asan lab && ./build/asan/lab/bug05_uninit     # does ASan see it? Why not?
 *
 * (clang's -fsanitize=memory is the sanitizer for this class of bug.)
 */
#include <stdio.h>
#include <string.h>

struct link_state {
    char name[12];
    int admin_up;
    int oper_up;
    unsigned speed_mbps;
};

static void read_link(struct link_state *ls, const char *name, int admin_up)
{
    memset(ls, 0, sizeof *ls);
    snprintf(ls->name, sizeof ls->name, "%s", name);
    ls->admin_up = admin_up;
    if (admin_up) {
        ls->oper_up = 1;
        ls->speed_mbps = 10000;
    }
    /* admin-down links: forgot to set oper_up and speed */
}

static void report(const struct link_state *ls)
{
    if (ls->oper_up)
        printf("%-10s up   %u Mb/s\n", ls->name, ls->speed_mbps);
    else
        printf("%-10s down\n", ls->name);
}

int main(void)
{
    struct link_state links[3];
    read_link(&links[0], "Te0/0/0", 1);
    read_link(&links[1], "Te0/0/1", 0);
    read_link(&links[2], "Te0/0/2", 1);
    for (int i = 0; i < 3; i++)
        report(&links[i]);
    return 0;
}
