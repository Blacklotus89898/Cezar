/*
 * ex02_ipc — processes and inter-process communication.
 *
 *   fork()   duplicates the process (COW). Returns 0 in the child, pid in the parent.
 *   execvp() replaces the process image; fds without O_CLOEXEC survive it.
 *   pipe()   gives [0]=read end, [1]=write end. A reader sees EOF only when EVERY
 *            copy of the write end is closed — forgetting to close one copy in the
 *            parent or the other child is the #1 cause of pipelines that hang.
 *   dup2(fd, STDOUT_FILENO) redirects stdout before exec.
 *   waitpid() reaps the child (else: zombie). Decode with WIFEXITED/WEXITSTATUS,
 *            WIFSIGNALED/WTERMSIG.
 *   read()/write() can return short counts and fail with EINTR — loop.
 *
 * Shared memory between processes: mmap(MAP_SHARED | MAP_ANONYMOUS) before fork.
 * A pthread mutex placed in shared memory must be initialised with
 * PTHREAD_PROCESS_SHARED or its behaviour across processes is undefined.
 */
#ifndef EX02_IPC_H
#define EX02_IPC_H

#include <stddef.h>
#include <sys/types.h>

/* Run argv[0] (PATH lookup) with stdout captured into out (always NUL-terminated,
 * truncated if needed; keep draining the pipe even when out is full so the child
 * never blocks). *exit_code gets the exit status, or 128+signal if it was killed,
 * or 127 if exec failed. Returns the number of bytes stored (excluding NUL) or -1. */
ssize_t run_capture(char *const argv[], char *out, size_t out_size, int *exit_code);

/* Equivalent of the shell `a | b`, capturing b's stdout into out (NUL-terminated).
 * Returns bytes stored or -1. Both children must be reaped. */
ssize_t run_pipeline(char *const a[], char *const b[], char *out, size_t out_size);

/* Fork nprocs children; each increments a counter in shared memory `iters` times
 * while holding a process-shared pthread mutex. Wait for all; return the final count. */
long shm_parallel_count(int nprocs, long iters);

#endif
