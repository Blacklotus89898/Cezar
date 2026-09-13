/*
 * ex01_vm — virtual memory, observed from user space.
 *
 * Things you should be able to explain after this exercise:
 *   - A process sees a private virtual address space; the kernel maps virtual
 *     pages to physical frames lazily. mmap() only reserves address space —
 *     physical memory is assigned on FIRST TOUCH via a page fault.
 *   - Minor fault: page is materialised without disk I/O (zero page, page cache).
 *     Major fault: needs disk I/O (swapped-out or file page not in cache).
 *   - /proc/self/maps lists every VMA: range, permissions, offset, device, inode, path.
 *   - fork() does NOT copy memory. Parent and child share pages marked read-only;
 *     the first write triggers a fault and the kernel copies that one page
 *     (copy-on-write). MAP_SHARED pages are genuinely shared instead.
 *   - mprotect() changes page permissions; touching a PROT_NONE page raises
 *     SIGSEGV. That's how guard pages (thread stacks, ASan, JITs) work.
 */
#ifndef EX01_VM_H
#define EX01_VM_H

#include <stddef.h>
#include <stdint.h>

long vm_page_size(void);

/* Number of lines in /proc/self/maps (i.e. number of VMAs), or -1. */
long count_mappings(void);

/* Find the VMA containing addr in /proc/self/maps.
 * perms receives the 4-char permission string + NUL (e.g. "r-xp").
 * path receives the pathname column (may be empty, "[heap]", "[stack]", a file).
 * Returns 0 if found, -1 if not. */
int find_mapping(uintptr_t addr, char perms[5], char *path, size_t path_size);

/* Minor page faults incurred by this process so far (getrusage). */
long minor_faults(void);

/* Write one byte to each of npages pages starting at p. Returns the number of
 * minor faults that happened during the loop. */
long touch_pages(void *p, size_t npages);

/* Map one anonymous page (MAP_SHARED if shared, else MAP_PRIVATE), store 'P',
 * fork; the child stores 'C' and _exits; the parent waits. Returns 1 if the
 * parent now sees 'C', 0 if it still sees 'P', -1 on error. */
int child_write_visible(int shared);

/* Map two pages, make the second PROT_NONE, and touch it. Catch the SIGSEGV
 * (sigaction + sigsetjmp/siglongjmp), restore the old handler, unmap.
 * Returns 1 if the fault was caught, 0 if no fault happened, -1 on error. */
int guard_page_faults(void);

#endif
