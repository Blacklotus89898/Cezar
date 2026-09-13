#include "ipc.h"

#include <errno.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

/* Read everything from fd until EOF into out (keeps draining after out is full). */
static ssize_t drain(int fd, char *out, size_t out_size)
{
    size_t stored = 0;
    char scratch[4096];
    for (;;) {
        ssize_t n = read(fd, scratch, sizeof scratch);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (n == 0)
            break;
        size_t room = out_size > 0 ? out_size - 1 - stored : 0;
        size_t take = (size_t)n < room ? (size_t)n : room;
        memcpy(out + stored, scratch, take);
        stored += take;
    }
    if (out_size > 0)
        out[stored] = '\0';
    return (ssize_t)stored;
}

static int decode_status(int status)
{
    if (WIFEXITED(status))
        return WEXITSTATUS(status);
    if (WIFSIGNALED(status))
        return 128 + WTERMSIG(status);
    return -1;
}

static int wait_child(pid_t pid, int *status)
{
    for (;;) {
        if (waitpid(pid, status, 0) == pid)
            return 0;
        if (errno != EINTR)
            return -1;
    }
}

ssize_t run_capture(char *const argv[], char *out, size_t out_size, int *exit_code)
{
    int fds[2];
    if (pipe(fds) != 0)
        return -1;
    pid_t pid = fork();
    if (pid < 0) {
        close(fds[0]);
        close(fds[1]);
        return -1;
    }
    if (pid == 0) {
        close(fds[0]);
        if (dup2(fds[1], STDOUT_FILENO) < 0)
            _exit(127);
        close(fds[1]);
        execvp(argv[0], argv);
        _exit(127); /* only reached if exec failed */
    }
    close(fds[1]); /* parent must close its write end or read() never sees EOF */
    ssize_t n = drain(fds[0], out, out_size);
    close(fds[0]);
    int status;
    if (wait_child(pid, &status) != 0)
        return -1;
    if (exit_code)
        *exit_code = decode_status(status);
    return n;
}

ssize_t run_pipeline(char *const a[], char *const b[], char *out, size_t out_size)
{
    int ab[2], cap[2];
    if (pipe(ab) != 0)
        return -1;
    if (pipe(cap) != 0) {
        close(ab[0]);
        close(ab[1]);
        return -1;
    }
    pid_t pa = fork();
    if (pa == 0) {
        dup2(ab[1], STDOUT_FILENO);
        close(ab[0]); close(ab[1]); close(cap[0]); close(cap[1]);
        execvp(a[0], a);
        _exit(127);
    }
    pid_t pb = fork();
    if (pb == 0) {
        dup2(ab[0], STDIN_FILENO);
        dup2(cap[1], STDOUT_FILENO);
        close(ab[0]); close(ab[1]); close(cap[0]); close(cap[1]);
        execvp(b[0], b);
        _exit(127);
    }
    /* Parent closes everything except the capture read end. If the parent kept
     * ab[1] open, `b` would never see EOF on stdin and the pipeline would hang. */
    close(ab[0]);
    close(ab[1]);
    close(cap[1]);
    ssize_t n = (pa < 0 || pb < 0) ? -1 : drain(cap[0], out, out_size);
    close(cap[0]);
    int st;
    if (pa > 0)
        wait_child(pa, &st);
    if (pb > 0)
        wait_child(pb, &st);
    return n;
}

struct shared_counter {
    pthread_mutex_t mu;
    long value;
};

long shm_parallel_count(int nprocs, long iters)
{
    struct shared_counter *sc = mmap(NULL, sizeof *sc, PROT_READ | PROT_WRITE,
                                     MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if (sc == MAP_FAILED)
        return -1;
    pthread_mutexattr_t attr;
    pthread_mutexattr_init(&attr);
    pthread_mutexattr_setpshared(&attr, PTHREAD_PROCESS_SHARED);
    pthread_mutex_init(&sc->mu, &attr);
    pthread_mutexattr_destroy(&attr);
    sc->value = 0;

    pid_t *pids = calloc((size_t)nprocs, sizeof *pids);
    if (!pids) {
        munmap(sc, sizeof *sc);
        return -1;
    }
    for (int i = 0; i < nprocs; i++) {
        pids[i] = fork();
        if (pids[i] == 0) {
            for (long k = 0; k < iters; k++) {
                pthread_mutex_lock(&sc->mu);
                sc->value++;
                pthread_mutex_unlock(&sc->mu);
            }
            _exit(0);
        }
    }
    for (int i = 0; i < nprocs; i++) {
        int st;
        if (pids[i] > 0)
            wait_child(pids[i], &st);
    }
    free(pids);
    long result = sc->value;
    pthread_mutex_destroy(&sc->mu);
    munmap(sc, sizeof *sc);
    return result;
}
