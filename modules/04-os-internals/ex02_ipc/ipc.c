#include "ipc.h"

#include <errno.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>


ssize_t run_capture(char *const argv[], char *out, size_t out_size, int *exit_code)
{
    (void)argv;
    (void)exit_code;
    if (out_size > 0)
        out[0] = '\0';
    return -1; /* TODO: pipe, fork, dup2, execvp, close fds, drain, waitpid */
}

ssize_t run_pipeline(char *const a[], char *const b[], char *out, size_t out_size)
{
    (void)a;
    (void)b;
    if (out_size > 0)
        out[0] = '\0';
    return -1; /* TODO: two pipes, two forks. Close every unused fd in every process. */
}


long shm_parallel_count(int nprocs, long iters)
{
    (void)nprocs;
    (void)iters;
    return -1; /* TODO */
}
