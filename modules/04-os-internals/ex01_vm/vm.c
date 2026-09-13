#include "vm.h"

#include <inttypes.h>
#include <setjmp.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

long vm_page_size(void)
{
    return sysconf(_SC_PAGESIZE);
}

long count_mappings(void)
{
    return -1; /* TODO */
}

int find_mapping(uintptr_t addr, char perms[5], char *path, size_t path_size)
{
    /* TODO: fgets each line, sscanf "%lx-%lx %4s ..." and use %n to find where the path starts */
    return -1;
}

long minor_faults(void)
{
    return -1; /* TODO: getrusage */
}

long touch_pages(void *p, size_t npages)
{
    (void)p;
    (void)npages;
    return 0; /* TODO */
}

int child_write_visible(int shared)
{
    (void)shared;
    return -1; /* TODO */
}


int guard_page_faults(void)
{
    return -1; /* TODO: mmap 2 pages, mprotect PROT_NONE, sigaction + sigsetjmp, touch */
}
