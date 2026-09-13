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
    FILE *f = fopen("/proc/self/maps", "r");
    if (!f)
        return -1;
    long n = 0;
    int c, last = '\n';
    while ((c = fgetc(f)) != EOF) {
        if (c == '\n')
            n++;
        last = c;
    }
    if (last != '\n')
        n++;
    fclose(f);
    return n;
}

int find_mapping(uintptr_t addr, char perms[5], char *path, size_t path_size)
{
    FILE *f = fopen("/proc/self/maps", "r");
    if (!f)
        return -1;
    char line[4096];
    int rc = -1;
    while (fgets(line, sizeof line, f)) {
        /* 55d0c8a4b000-55d0c8a4d000 r--p 00000000 08:01 1234   /usr/bin/cat */
        uintptr_t lo, hi;
        char p[5];
        int consumed = 0;
        if (sscanf(line, "%" SCNxPTR "-%" SCNxPTR " %4s %*s %*s %*s%n", &lo, &hi, p, &consumed) < 3)
            continue;
        if (addr < lo || addr >= hi)
            continue;
        memcpy(perms, p, 5);
        const char *rest = line + consumed;
        while (*rest == ' ' || *rest == '\t')
            rest++;
        size_t len = strcspn(rest, "\n");
        if (path_size > 0) {
            if (len >= path_size)
                len = path_size - 1;
            memcpy(path, rest, len);
            path[len] = '\0';
        }
        rc = 0;
        break;
    }
    fclose(f);
    return rc;
}

long minor_faults(void)
{
    struct rusage ru;
    if (getrusage(RUSAGE_SELF, &ru) != 0)
        return -1;
    return ru.ru_minflt;
}

long touch_pages(void *p, size_t npages)
{
    long ps = vm_page_size();
    long before = minor_faults();
    for (size_t i = 0; i < npages; i++)
        ((char *)p)[i * (size_t)ps] = 1;
    return minor_faults() - before;
}

int child_write_visible(int shared)
{
    long ps = vm_page_size();
    int flags = MAP_ANONYMOUS | (shared ? MAP_SHARED : MAP_PRIVATE);
    char *page = mmap(NULL, (size_t)ps, PROT_READ | PROT_WRITE, flags, -1, 0);
    if (page == MAP_FAILED)
        return -1;
    page[0] = 'P';
    pid_t pid = fork();
    if (pid < 0) {
        munmap(page, (size_t)ps);
        return -1;
    }
    if (pid == 0) {
        page[0] = 'C';
        _exit(0); /* _exit, not exit: don't run the parent's atexit handlers/stdio flush twice */
    }
    int status;
    if (waitpid(pid, &status, 0) != pid) {
        munmap(page, (size_t)ps);
        return -1;
    }
    int visible = page[0] == 'C';
    munmap(page, (size_t)ps);
    return visible;
}

static sigjmp_buf g_jmp;

static void on_segv(int sig)
{
    (void)sig;
    siglongjmp(g_jmp, 1); /* jump out of the handler, restoring the signal mask */
}

int guard_page_faults(void)
{
    long ps = vm_page_size();
    char *mem = mmap(NULL, 2 * (size_t)ps, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (mem == MAP_FAILED)
        return -1;
    if (mprotect(mem + ps, (size_t)ps, PROT_NONE) != 0) {
        munmap(mem, 2 * (size_t)ps);
        return -1;
    }
    struct sigaction sa, old;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_segv;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGSEGV, &sa, &old);

    volatile int caught = 0; /* volatile: value must survive siglongjmp */
    if (sigsetjmp(g_jmp, 1) == 0) {
        mem[0] = 1;          /* fine */
        mem[ps] = 1;         /* guard page: faults */
    } else {
        caught = 1;
    }
    sigaction(SIGSEGV, &old, NULL);
    munmap(mem, 2 * (size_t)ps);
    return caught;
}
