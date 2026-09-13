#include "vm.h"
#include "test.h"

#include <sys/mman.h>

static int global_data = 42;

TEST(page_size_is_sane)
{
    long ps = vm_page_size();
    CHECK(ps >= 4096);
    CHECK((ps & (ps - 1)) == 0);
}

TEST(mmap_adds_a_mapping)
{
    long before = count_mappings();
    CHECK(before > 5);
    /* PROT_NONE between two RW regions prevents the kernel merging VMAs. */
    size_t ps = (size_t)vm_page_size();
    char *m = mmap(NULL, 3 * ps, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    CHECK(m != MAP_FAILED);
    mprotect(m + ps, ps, PROT_NONE);
    long after = count_mappings();
    munmap(m, 3 * ps);
    CHECK(after >= before + 2);
}

TEST(find_mapping_classifies_addresses)
{
    char perms[5], path[512];
    int local = 0;

    CHECK_EQ(find_mapping((uintptr_t)&local, perms, path, sizeof path), 0);
    CHECK_STREQ(path, "[stack]");
    CHECK(perms[0] == 'r' && perms[1] == 'w');

    CHECK_EQ(find_mapping((uintptr_t)&test_find_mapping_classifies_addresses, perms, path, sizeof path), 0);
    CHECK_EQ(perms[2], 'x');                 /* code is executable ... */
    CHECK_EQ(perms[1], '-');                 /* ... and not writable (W^X) */
    CHECK(strstr(path, "run_tests") != NULL); /* mapped from our own binary */

    CHECK_EQ(find_mapping((uintptr_t)&global_data, perms, path, sizeof path), 0);
    CHECK_EQ(perms[1], 'w');

    CHECK_EQ(find_mapping(0x10, perms, path, sizeof path), -1); /* null page is never mapped */
}

TEST(first_touch_faults_second_does_not)
{
    size_t n = 512;
    size_t ps = (size_t)vm_page_size();
    char *m = mmap(NULL, n * ps, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    CHECK(m != MAP_FAILED);
    CHECK(minor_faults() > 0);
    long first = touch_pages(m, n);
    long second = touch_pages(m, n);
    munmap(m, n * ps);
    /* Transparent huge pages can satisfy many 4K touches with one fault, so the
     * lower bound is loose. The second pass must be (nearly) fault-free. */
    printf("    first touch: %ld faults, second touch: %ld faults\n", first, second);
    CHECK(first >= 1);
    CHECK(second < first || first <= 2);
    CHECK(second <= 4);
}

TEST(fork_is_copy_on_write)
{
    CHECK_EQ(child_write_visible(0), 0); /* MAP_PRIVATE: child's write copied the page */
    CHECK_EQ(child_write_visible(1), 1); /* MAP_SHARED: same physical page */
}

TEST(guard_page_raises_sigsegv)
{
    CHECK_EQ(guard_page_faults(), 1);
    CHECK_EQ(guard_page_faults(), 1); /* handler restored & re-armable */
}
