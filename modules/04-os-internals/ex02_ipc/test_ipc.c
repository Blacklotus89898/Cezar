#include "ipc.h"
#include "test.h"

#include <dirent.h>
#include <unistd.h>

static int count_open_fds(void)
{
    int n = 0;
    DIR *d = opendir("/proc/self/fd");
    if (!d)
        return -1;
    while (readdir(d))
        n++;
    closedir(d);
    return n;
}

TEST(capture_simple_output)
{
    char out[64];
    int code = -1;
    char *const argv[] = {"echo", "hello router", NULL};
    CHECK_EQ(run_capture(argv, out, sizeof out, &code), 13);
    CHECK_STREQ(out, "hello router\n");
    CHECK_EQ(code, 0);
}

TEST(capture_exit_code_and_signal)
{
    char out[16];
    int code = -1;
    char *const fail[] = {"sh", "-c", "exit 3", NULL};
    CHECK(run_capture(fail, out, sizeof out, &code) >= 0);
    CHECK_EQ(code, 3);
    char *const killed[] = {"sh", "-c", "kill -9 $$", NULL};
    CHECK(run_capture(killed, out, sizeof out, &code) >= 0);
    CHECK_EQ(code, 128 + 9);
    char *const missing[] = {"definitely-not-a-real-binary-xyz", NULL};
    CHECK(run_capture(missing, out, sizeof out, &code) >= 0);
    CHECK_EQ(code, 127);
}

TEST(capture_large_output_truncates_without_deadlock)
{
    /* 1 MB of output is far bigger than the 64 KB pipe buffer: if the parent stops
     * reading when `out` is full, the child blocks on write forever. */
    char out[100];
    int code = -1;
    char *const argv[] = {"head", "-c", "1000000", "/dev/zero", NULL};
    CHECK_EQ(run_capture(argv, out, sizeof out, &code), 99);
    CHECK_EQ(code, 0);
    CHECK_EQ(out[99], '\0');
}

TEST(capture_does_not_leak_fds)
{
    char out[16];
    int code;
    char *const argv[] = {"true", NULL};
    int before = count_open_fds();
    for (int i = 0; i < 50; i++)
        run_capture(argv, out, sizeof out, &code);
    CHECK_EQ(count_open_fds(), before);
}

TEST(pipeline_sort)
{
    char out[64];
    char *const a[] = {"printf", "delta\\nalpha\\ncharlie\\nbravo\\n", NULL};
    char *const b[] = {"sort", NULL};
    CHECK_EQ(run_pipeline(a, b, out, sizeof out), 26);
    CHECK_STREQ(out, "alpha\nbravo\ncharlie\ndelta\n");
}

TEST(pipeline_closes_write_ends)
{
    /* `wc -c` only prints after EOF on stdin. A leaked write end = hang (test timeout). */
    char out[32];
    char *const a[] = {"head", "-c", "70000", "/dev/zero", NULL};
    char *const b[] = {"wc", "-c", NULL};
    CHECK(run_pipeline(a, b, out, sizeof out) > 0);
    CHECK_EQ(atoi(out), 70000);
}

TEST(shared_memory_counter_across_processes)
{
    CHECK_EQ(shm_parallel_count(4, 20000), 80000);
}
