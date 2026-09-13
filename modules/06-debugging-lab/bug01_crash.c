/*
 * bug01_crash — "the daemon segfaults when an operator configures an interface".
 *
 *   make lab && ./build/debug/lab/bug01_crash
 *
 * Tool: GDB (and core dumps). Don't read the code first — let the debugger lead.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct iface {
    char name[16];
    unsigned mtu;
    struct iface *next;
};

static struct iface *iface_list;

static void iface_add(const char *name, unsigned mtu)
{
    struct iface *i = calloc(1, sizeof *i);
    snprintf(i->name, sizeof i->name, "%s", name);
    i->mtu = mtu;
    i->next = iface_list;
    iface_list = i;
}

static struct iface *iface_find(const char *name)
{
    for (struct iface *i = iface_list; i; i = i->next)
        if (strcmp(i->name, name) == 0)
            return i;
    return NULL;
}

static int set_mtu(const char *name, unsigned mtu)
{
    struct iface *i = iface_find(name);
    if (!i) {
        fprintf(stderr, "%% interface %s does not exist\n", name);
        return -1;
    }
    unsigned old = i->mtu;
    i->mtu = mtu;
    printf("%s: mtu %u -> %u\n", name, old, mtu);
    return 0;
}

static void apply_config(const char *lines[], int n)
{
    for (int k = 0; k < n; k++) {
        char ifname[32];
        unsigned mtu;
        if (sscanf(lines[k], "interface %31s mtu %u", ifname, &mtu) == 2)
            set_mtu(ifname, mtu);
    }
}

int main(void)
{
    iface_add("Gi0/0/0", 1500);
    iface_add("Gi0/0/1", 1500);
    iface_add("Te0/1/0", 9216);
    const char *config[] = {
        "interface Gi0/0/0 mtu 9000",
        "interface Te0/1/0 mtu 1500",
        "interface Gi0/0/7 mtu 9000",
        "interface Gi0/0/1 mtu 4470",
    };
    apply_config(config, 4);
    while (iface_list) {
        struct iface *next = iface_list->next;
        free(iface_list);
        iface_list = next;
    }
    return 0;
}
