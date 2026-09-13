/*
 * ex04_pthreads_c — raw POSIX threads and C11 atomics (what kernel-adjacent and
 * embedded C codebases use; no std::thread there).
 *
 * 1) spinlock on top of atomic_flag. Spinlocks make sense only for VERY short
 *    critical sections on multicore machines (and in the kernel where you can't
 *    sleep). Busy-waiting forever on a preempted lock holder burns a whole core,
 *    so real user-space spinlocks back off: spin a bit, then sched_yield().
 *
 * 2) parallel_histogram: split work across threads. The trap is FALSE SHARING —
 *    if every thread increments a shared `hist[256]` (even atomically) they fight
 *    over the same cache lines and it's slower than one thread. Give each thread
 *    a private histogram and merge after pthread_join.
 *
 * 3) alternate: two threads must strictly take turns (thread A writes even
 *    numbers, B writes odd ones, output is 0,1,2,...). Classic mutex + condvar
 *    exercise; the predicate is "whose turn is it".
 */
#ifndef EX04_PAR_H
#define EX04_PAR_H

#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    atomic_flag locked;
} spinlock_t;

#define SPINLOCK_INIT { ATOMIC_FLAG_INIT }

void spin_lock(spinlock_t *s);
void spin_unlock(spinlock_t *s);
/* Returns 1 if acquired. */
int spin_trylock(spinlock_t *s);

/* Count byte values in data[0..n) using nthreads pthreads (nthreads >= 1).
 * hist is overwritten. Returns 0 on success, -1 if a thread could not be created. */
int parallel_histogram(const uint8_t *data, size_t n, int nthreads, uint64_t hist[256]);

/* Fill out[0..n) with 0..n-1 using exactly two threads that alternate:
 * the "even" thread writes every even index and the "odd" thread every odd index,
 * each writing out[i] = i AND recording which thread wrote it in who[i] (0 or 1).
 * The threads must hand off with a mutex + condition variable (no busy waiting).
 * Returns 0 on success. */
int alternate(int *out, int *who, int n);

#endif
