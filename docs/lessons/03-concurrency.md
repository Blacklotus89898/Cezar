# Lesson 03: Concurrency

**Prepares you for:** `modules/03-concurrency` (bounded queue → thread pool → SPSC ring → pthreads)
**JD lines:** *"demonstrated expertise in multi-threading, concurrency … asynchronous architectures"*

Routers are massively concurrent: packet workers on every core, protocol daemons, telemetry
exporters, management threads. Interviewers probe whether you can **see** a race, explain
**why** a lock or condvar is needed, avoid deadlocks, and reason about performance (contention,
false sharing, lock-free queues).

**Contents**
1. [Threads](#1-threads)
2. [Race conditions](#2-race-conditions)
3. [Mutexes](#3-mutexes)
4. [Deadlock](#4-deadlock)
5. [Condition variables](#5-condition-variables) → ex01
6. [Futures, promises, packaged_task, thread pools](#6-futures-promises-packaged_task-thread-pools) → ex02
7. [Atomics and lock-free programming](#7-atomics-and-lock-free-programming) → ex03
8. [CPU caches and false sharing](#8-cpu-caches-and-false-sharing) → ex03, ex04
9. [POSIX threads and C11 atomics in C](#9-posix-threads-and-c11-atomics-in-c) → ex04
10. [Other primitives you should know](#10-other-primitives-you-should-know)
11. [Exercise game plans](#11-exercise-game-plans)
12. [Interview questions](#12-interview-questions)

Compile the examples with `g++ -std=c++17 -Wall -g -pthread x.cpp -o x`. Add `-fsanitize=thread` to see races reported.

---

## 1. Threads

A **process** has its own address space. A **thread** is an independent flow of execution
*inside* a process. Threads share the heap, globals and file descriptors, but each has its own
**stack** and registers.

```
 process
 ┌───────────────────────────────────────────────┐
 │  code   globals   heap   open fds   (shared)   │
 │  ┌─────────┐  ┌─────────┐  ┌─────────┐          │
 │  │ stack T1│  │ stack T2│  │ stack T3│ (private) │
 │  └─────────┘  └─────────┘  └─────────┘          │
 └───────────────────────────────────────────────┘
```
- **Concurrency:** multiple tasks make progress in overlapping time (even on one core).
- **Parallelism:** tasks literally run at the same instant on different cores.

### std::thread
```cpp
#include <thread>
#include <vector>
#include <cstdio>

void worker(int id, int count) {
    for (int i = 0; i < count; i++)
        std::printf("worker %d: %d\n", id, i);
}

int main() {
    std::vector<std::thread> ts;
    for (int i = 0; i < 4; i++)
        ts.emplace_back(worker, i, 3);          // starts running immediately
    for (auto &t : ts)
        t.join();                               // wait for it to finish
    std::printf("cores: %u\n", std::thread::hardware_concurrency());
}
```
- You **must** `join()` (wait) or `detach()` (let it run independently) before a `std::thread` object is destroyed. Otherwise `std::terminate` kills the program. Prefer join.
- Arguments are **copied** into the thread. To pass a reference, use `std::ref(x)`, and make sure `x` outlives the thread.
- Lambdas are the usual way: `std::thread t([&counter] { counter++; });` (a reference capture, so ownership reasoning is on you).
- Output from multiple threads interleaves unpredictably. That's normal.

---

## 2. Race conditions

```cpp
long counter = 0;
void bump() { for (int i = 0; i < 1000000; i++) counter++; }

int main() {
    std::thread a(bump), b(bump);
    a.join(); b.join();
    std::printf("%ld\n", counter);     // expect 2000000; you'll see 1,1xx,xxx and it changes each run
}
```
`counter++` is **three** machine steps:
```
            thread A                   thread B              counter
            load  counter → 41                                  41
                                       load counter → 41        41
            add 1         → 42                                  41
            store         → 42                                  42
                                       add 1        → 42        42
                                       store        → 42        42   ← one increment LOST
```
- **Data race:** two threads access the same memory, at least one writes, with no synchronisation. That's **undefined behaviour** in C and C++.
- **Race condition** (the broader term): correctness depends on timing. You can have one even without a data race, e.g. check-then-act with two separately-locked operations.
- **Critical section:** code that must run by one thread at a time to keep an **invariant** true (e.g. "`size` equals the number of elements in the list").

**ThreadSanitizer** finds data races deterministically, even when the output happens to look right:
```bash
g++ -std=c++17 -g -fsanitize=thread -pthread race.cpp -o race && ./race
# WARNING: ThreadSanitizer: data race ... Write of size 8 ... Previous write ...
```

---

## 3. Mutexes

A mutex (mutual exclusion) lets one thread at a time into a critical section.

```cpp
#include <mutex>
std::mutex mu;
long counter = 0;

void bump() {
    for (int i = 0; i < 1000000; i++) {
        std::lock_guard<std::mutex> lk(mu);   // locks here
        counter++;
    }                                          // unlocks here (RAII, also on exceptions)
}
```

| Tool | Use when |
|---|---|
| `std::lock_guard<std::mutex>` | simple scope lock; can't unlock early |
| `std::unique_lock<std::mutex>` | you need to unlock or relock, or **use it with a condition variable** |
| `std::scoped_lock lk(m1, m2)` | locking several mutexes at once, deadlock-free (C++17) |
| `std::shared_mutex` + `std::shared_lock` | many readers, rare writers |

### What to lock, and for how long
- Protect **invariants**, not individual variables. If `head` and `count` must agree, lock around changes to both.
- Keep critical sections **short**. Never do I/O, sleep, or call unknown callbacks while holding a lock.
- **Contention** (threads waiting on the same lock) kills scaling. Options: smaller critical sections, per-thread data, sharding (one lock per bucket), or lock-free structures.

How a mutex works underneath (Linux): the uncontended lock is a single atomic CAS in user space. Only when contended does the thread call `futex(FUTEX_WAIT)` and sleep in the kernel. So an uncontended mutex is cheap, and a contended one costs syscalls and context switches.

---

## 4. Deadlock

```
thread 1: lock(A) ─────────► wants B ... waits forever
thread 2: lock(B) ─────────► wants A ... waits forever
```
All four **Coffman conditions** must hold for a deadlock:
1. mutual exclusion,
2. hold and wait (holding one lock while waiting for another),
3. no preemption (locks can't be taken away),
4. circular wait.

Break any one of them:
- **Lock ordering:** everyone takes locks in the same global order (by address, id, or level). This breaks circular wait.
- `std::scoped_lock lk(a, b);` acquires both with a deadlock-avoidance algorithm.
- `try_lock` with backoff.
- Don't call out to unknown code while holding a lock.
- Fewer locks: the best lock is no lock.

**Debugging a deadlock:** the process hangs at 0% CPU. Attach gdb (`gdb -p PID`) and run `thread apply all bt`. Two threads sit in `__lll_lock_wait`, each holding what the other wants. TSan reports *lock-order-inversion* even on runs that didn't hang. You'll do this in debugging-lab bug07.

Related failure modes:
- **Livelock:** threads keep reacting to each other and make no progress (at 100% CPU).
- **Starvation:** one thread never gets the lock.
- **Priority inversion:** a low-priority thread holds a lock, a high-priority thread waits, and a medium-priority thread preempts the low one, so the high one waits indefinitely. The fix is **priority inheritance** (the Mars Pathfinder bug). It matters a lot on RTOSes.

---

## 5. Condition variables

**The problem:** a consumer needs to wait until a queue is non-empty. Busy-waiting (`while (q.empty()) {}`) burns a core. Sleeping in a loop adds latency. What we want is to *sleep until someone tells us things changed*.

```cpp
#include <condition_variable>
#include <deque>
#include <mutex>

std::mutex mu;
std::condition_variable cv;
std::deque<int> q;

void producer() {
    {
        std::lock_guard<std::mutex> lk(mu);
        q.push_back(42);                          // 1. change the state under the lock
    }
    cv.notify_one();                              // 2. wake a waiter
}

void consumer() {
    std::unique_lock<std::mutex> lk(mu);
    cv.wait(lk, [] { return !q.empty(); });       // 3. sleep until the predicate is true
    int v = q.front(); q.pop_front();             //    here we hold the lock AND the predicate holds
}
```

### What `cv.wait(lk, pred)` does
```
while (!pred()) {
    atomically: unlock mu + go to sleep     ← atomic, so a notify can't slip in between
    ... woken up (by notify, or spuriously) ...
    re-lock mu
}
```
The three rules:
1. **Always wait with a predicate** (or a `while` loop). Wakeups can be **spurious** (no notify happened), and another thread may have **stolen** the item between the notify and your wakeup.
2. **Always change the shared state while holding the mutex**, *then* notify. If you change state without the lock, a consumer can check the predicate, see false, and go to sleep just after your notify: a **lost wakeup**.
3. The mutex protects the **state** (the queue). The condvar is only a signalling mechanism, with no memory of past notifies.

### Bounded producer/consumer (the shape of ex01)
```
producers ──push──►  [ bounded queue, capacity N ]  ──pop──► consumers
                     not_full  cv: producers wait here when size == N
                     not_empty cv: consumers wait here when size == 0
```
- **Bounded** gives **backpressure**: when consumers fall behind, producers block instead of using unlimited memory.
- `notify_one` is for "one item arrived, one waiter can proceed". `notify_all` is for "state changed for everyone", like **shutdown**.
- **Close/shutdown semantics:** set `closed = true` under the lock, then `notify_all` on both cvs. Waiting producers wake and fail. Consumers keep draining remaining items, and return "nothing" only when the queue is closed **and** empty.
- Timed waits: `cv.wait_for(lk, 50ms, pred)` returns the predicate's value when it gives up.

### Check yourself
1. Why must `wait` take the mutex as a parameter?
2. A consumer uses `if (q.empty()) cv.wait(lk);` instead of a predicate. Give two ways this breaks.
3. Why does shutdown use `notify_all` rather than `notify_one`?

<details><summary>Answers</summary>

1. It has to release the mutex **atomically** with going to sleep (otherwise producers could never push), and re-acquire it before returning.
2. (a) A spurious wakeup returns with the queue still empty, so `front()` on an empty deque is UB. (b) Two consumers are woken by two notifies, but another thread took an item in between, so one finds the queue empty.
3. Every blocked thread must see the closed state and exit. `notify_one` would leave the rest asleep forever, and `join()` would hang.
</details>

---

## 6. Futures, promises, packaged_task, thread pools

### Getting a result back from another thread
```cpp
#include <future>

std::promise<int> prom;                       // the WRITE end
std::future<int> fut = prom.get_future();     // the READ end

std::thread t([p = std::move(prom)]() mutable {
    p.set_value(42);                           // or p.set_exception(std::current_exception())
});
int v = fut.get();                             // blocks until set; rethrows a stored exception
t.join();
```
`std::packaged_task<R()>` wraps a callable and owns the promise. Calling the task runs the function and stores its return value, **or the exception it threw**, into the future:
```cpp
std::packaged_task<int()> task([] { return 6 * 7; });
std::future<int> f = task.get_future();
std::thread t(std::move(task));                // packaged_task is move-only
std::printf("%d\n", f.get());                  // 42
t.join();
```
`std::async(std::launch::async, fn)` combines both, but you don't control the threads. (Also, its future's destructor blocks.)

### Why thread pools
Creating a thread costs ~10–50 µs (clone, stack allocation, scheduling). A **pool** creates N workers once, and they pull tasks from a shared queue:
```
 submit(f) ──► [ task queue (mutex + condvar) ] ──► worker 1 ─ runs task, sets future
                                                ──► worker 2
                                                ──► worker N
```
Design points (ex02):
- The queue holds `std::function<void()>`. It needs **copyable** callables, but `packaged_task` is move-only, so wrap it in a `std::shared_ptr` and capture that.
- The worker loop: wait for `stop || !queue.empty()`, pop **under the lock**, **release the lock**, then run the task. Running tasks under the lock serialises everything, and it deadlocks if a task calls `submit`.
- Exit when `stop && queue.empty()`, so already-queued work is drained.
- Shutdown: set `stop` under the lock, `notify_all`, `join` all. Make it idempotent (safe to call twice).
- `submit` after shutdown should throw.

### Deducing the return type
```cpp
template <typename F, typename... Args>
auto submit(F &&f, Args &&...args) -> std::future<std::invoke_result_t<F, Args...>>;
// invoke_result_t<F, Args...> = the type you get by calling f(args...)
```
To store the callable plus arguments for later, capture them in a lambda:
```cpp
[fn = std::forward<F>(f), tup = std::make_tuple(std::forward<Args>(args)...)]() mutable {
    return std::apply(std::move(fn), std::move(tup));   // calls fn(args...)
}
```

---

## 7. Atomics and lock-free programming

### std::atomic operations
```cpp
std::atomic<uint64_t> n{0};
n.fetch_add(1);                       // atomic ++ (returns old)
n.store(5);  n.load();
uint64_t expected = 5;
bool ok = n.compare_exchange_strong(expected, 6);   // if n == expected: n = 6, return true
                                                     // else: expected = current n, return false
```
- Each operation is atomic. **A sequence of operations is not.** `if (n.load() == 0) n.store(1);` is still a race. Use CAS for check-then-act.
- `compare_exchange_weak` may fail spuriously (cheaper on some CPUs), so use it inside a loop.

### Lock-free vs wait-free
- **Blocking:** a thread holding a lock can stop everyone (e.g. it gets descheduled).
- **Lock-free:** some thread always makes progress (typical: CAS retry loops).
- **Wait-free:** every thread finishes in a bounded number of steps (e.g. SPSC ring operations).

Lock-free doesn't automatically mean faster. Its value is avoiding **lock contention, syscalls and priority inversion**, and keeping tail latency predictable.

### The single-producer / single-consumer (SPSC) ring: lock-free with two atomics
```
          producer thread ONLY writes head       consumer thread ONLY writes tail
                           ▼                                  ▼
 slots:  [ . | . | x | x | x | x | . | . ]
                   ↑tail           ↑head
 push: read head (own), read tail (other side)
       if head - tail == N → full
       write slot[head & mask]          ← 1. write the data
       head.store(head + 1)             ← 2. THEN publish it
 pop:  read tail (own), read head (other side)
       if head == tail → empty
       read slot[tail & mask]
       tail.store(tail + 1)
```
Why it's safe with no lock:
- Each index has **exactly one writer**, so there are no lost updates.
- The producer's view of `tail` may be **stale**, which can only make the ring look **fuller** than it is. That's safe (it just retries).
- The consumer's stale `head` makes the ring look **emptier**. Also safe.
- The producer writes the slot **before** publishing `head`, so the consumer never reads an unwritten slot.

This is DPDK's `rte_ring` (SP/SC mode), the Linux `kfifo` with one reader and one writer, and the queue between NIC RX threads and workers. With **multiple** producers you need CAS on `head`, and it gets much harder (the ABA problem, below).

### The ABA problem (lock-free stacks and lists)
Thread 1 reads top = A, planning `CAS(top, A → A.next)`. Meanwhile thread 2 pops A, pops B, and pushes A back (the same address, reused). Thread 1's CAS succeeds (top is A again), but `A.next` is stale, so the structure is corrupted. Fixes: tagged pointers or version counters, hazard pointers, epoch-based reclamation / RCU.

### memory_order (a short version)
`load(std::memory_order_acquire)`, `store(..., release)`, `relaxed`: these are hints about the consistency the algorithm needs. The default (`seq_cons`) is always correct. `relaxed` is fine when a variable has a single writer or ordering doesn't matter. On x86 they compile to almost the same code. Use the defaults unless you can justify the change.

---

## 8. CPU caches and false sharing

```
 core 0                 core 1
 L1 (32K, ~1ns)         L1
 L2 (1M,  ~4ns)         L2
 └────────── L3 shared (tens of MB, ~15ns) ──────────┘
            DRAM (~100ns)
```
- Memory moves between RAM and cache in **64-byte cache lines**.
- When core 0 **writes** a cache line, core 1's copy of that line is invalidated and must be re-fetched.

**False sharing:** two threads write *different* variables that happen to sit on the *same* cache line, so the line ping-pongs between cores. Throughput can collapse below single-threaded speed.
```cpp
struct Counters { std::atomic<uint64_t> a, b; };     // a and b on one cache line
// thread 1 writes a, thread 2 writes b → constant invalidation

struct Better {
    alignas(64) std::atomic<uint64_t> a;             // each starts a new cache line
    alignas(64) std::atomic<uint64_t> b;
};
```
Cures:
- `alignas(64)` padding between independently-written hot fields.
- **Per-thread data merged at the end.** The fastest counter is one that only one thread ever touches: ex04's histogram, and the capstone's per-worker stats.
- `std::hardware_destructive_interference_size` (C++17; not always available in compilers) is the standard name for 64.

---

## 9. POSIX threads and C11 atomics in C

Kernel-adjacent and embedded C code uses pthreads directly.

```c
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>

struct job { int id; long result; };

static void *worker(void *arg) {           /* signature: void *(*)(void *) */
    struct job *j = arg;
    j->result = (long)j->id * 100;
    return NULL;
}

int main(void) {
    pthread_t tids[4];
    struct job jobs[4];
    for (int i = 0; i < 4; i++) {
        jobs[i].id = i;
        if (pthread_create(&tids[i], NULL, worker, &jobs[i]) != 0)   /* returns an error number, not -1 */
            return 1;
    }
    for (int i = 0; i < 4; i++)
        pthread_join(tids[i], NULL);
    for (int i = 0; i < 4; i++)
        printf("%ld\n", jobs[i].result);
}
```
- **Pass per-thread data through the `void *` argument**, one struct per thread. Never pass `&i` of a loop counter: every thread would read the same, changing, variable.
- Mutex: `pthread_mutex_t m = PTHREAD_MUTEX_INITIALIZER; pthread_mutex_lock(&m); ... pthread_mutex_unlock(&m);`
- Condvar: `pthread_cond_wait(&cv, &m)` **inside a `while (!predicate)` loop**, and `pthread_cond_signal` / `pthread_cond_broadcast`.
- C11 atomics: `atomic_int x; atomic_fetch_add(&x, 1);` and `atomic_flag f = ATOMIC_FLAG_INIT; atomic_flag_test_and_set(&f); atomic_flag_clear(&f);`

### Spinlocks
```c
while (atomic_flag_test_and_set(&lock))   /* returns the OLD value: true means someone holds it */
    ;                                     /* spin */
/* critical section */
atomic_flag_clear(&lock);
```
- A spinlock busy-waits instead of sleeping. It's only good when the critical section is a few instructions **and** the holder is running on another core.
- In user space, the holder can be **preempted**, leaving everyone spinning for a whole time slice. So back off: after N spins, `sched_yield()`.
- The kernel uses spinlocks where sleeping is illegal (interrupt context), and disables preemption while holding one.

### Splitting work across threads
```
data: [......................................................]  n bytes, T threads
chunk = n / T
thread t: [t*chunk, (t+1)*chunk)    last thread: [(T-1)*chunk, n)  ← takes the remainder
```
Each thread writes only its **own** result struct, and you merge after `pthread_join`. There's no locking, and no false sharing if the result structs are separate objects.

---

## 10. Other primitives you should know

| Primitive | What | When |
|---|---|---|
| `std::shared_mutex` / `pthread_rwlock_t` | many readers or one writer | read-mostly tables (e.g. config) |
| semaphore (`sem_t`, C++20 `std::counting_semaphore`) | a counter of permits | limiting concurrency, signalling in C/RTOS |
| `thread_local` / `__thread` | a per-thread instance of a variable | per-thread caches, errno |
| `std::call_once` / `pthread_once` | run init exactly once | lazy singletons |
| barrier (`pthread_barrier_t`) | wait until N threads arrive | synchronized benchmark start |
| **RCU** (read-copy-update) | readers take no lock at all; writers copy, publish a pointer atomically, and free after a grace period | Linux routing tables, read-mostly data at huge scale |
| seqlock | writers bump a sequence number; readers retry if it changed | small, frequently-read structs (kernel timekeeping) |

**Event loops vs threads.** An alternative to many threads is one thread multiplexing thousands of connections with `epoll` (Lesson 05). Real systems combine the two: one event loop per core.

---

## Warm-ups

- **W1. See the race.** Run the §2 counter with 4 threads 5 times. Then build with `-fsanitize=thread` and read the report. Fix it with (a) `std::mutex` and (b) `std::atomic<long>`, and time each with `time ./x`.
- **W2. Ping-pong.** Two threads print `ping` and `pong` strictly alternately, 5 times each, using one mutex, one condvar and a `bool ping_turn`.
- **W3. Unbounded blocking queue.** `class Queue { void push(int); int pop(); }`, where `pop` blocks when empty. Test it with 2 producers pushing 1..1000 and 2 consumers summing. (ex01 adds capacity, `close()`, `try_` and timed versions.)
- **W4. Futures.** Split a `std::vector<long>` of 10 million numbers into 4 parts, sum each with `std::async(std::launch::async, ...)`, and add up the `.get()` results.
- **W5. False sharing.** 4 threads each increment their own element of `std::atomic<long> counts[4]` 50 million times. Time it. Then use `struct alignas(64) Padded { std::atomic<long> v; }; Padded counts[4];` and time it again.

<details><summary>W2 solution</summary>

```cpp
#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <thread>

int main() {
    std::mutex mu;
    std::condition_variable cv;
    bool ping_turn = true;

    auto player = [&](bool is_ping) {
        for (int i = 0; i < 5; i++) {
            std::unique_lock<std::mutex> lk(mu);
            cv.wait(lk, [&] { return ping_turn == is_ping; });
            std::puts(is_ping ? "ping" : "pong");
            ping_turn = !ping_turn;
            cv.notify_all();   // notify_all: with exactly 2 threads notify_one works too, but all is safer
        }
    };
    std::thread a(player, true), b(player, false);
    a.join(); b.join();
}
```
</details>

<details><summary>W3 solution</summary>

```cpp
#include <condition_variable>
#include <deque>
#include <mutex>

class Queue {
public:
    void push(int v) {
        { std::lock_guard<std::mutex> lk(mu_); q_.push_back(v); }
        cv_.notify_one();
    }
    int pop() {
        std::unique_lock<std::mutex> lk(mu_);
        cv_.wait(lk, [this] { return !q_.empty(); });
        int v = q_.front();
        q_.pop_front();
        return v;
    }
private:
    std::mutex mu_;
    std::condition_variable cv_;
    std::deque<int> q_;
};
```
</details>

---

## 11. Exercise game plans

### ex01_bounded_queue (≈60 min)
State: `mu_`, `not_full_`, `not_empty_`, `q_`, `cap_`, `closed_`.
1. `try_push`: lock, and if `closed_` or full, return false. Push, unlock, `not_empty_.notify_one()`.
2. `push`: `unique_lock`, `not_full_.wait(lk, closed || size < cap)`, return false if closed, else push, unlock, notify `not_empty_`.
3. Write a private helper `take_locked(lk)`: if empty, return `nullopt`. Otherwise move out the front, pop, unlock, `not_full_.notify_one()`, return.
4. `pop`: wait on `not_empty_` for `closed || !empty`, then `take_locked`. `try_pop`: lock, then `take_locked`. `pop_for`: `wait_for` with the same predicate, then `take_locked`.
5. `close`: set `closed_` under the lock, then `notify_all` on **both** cvs.
Tests check blocking behaviour, close waking everyone, draining after close, and exactly-once delivery with 4×4 threads. Run with `MODE=tsan`.

### ex02_thread_pool (≈60 min)
1. Constructor: start N workers running `worker_loop` (the `nthreads == 0` case → 1).
2. `worker_loop`: in a loop, inside a scope, lock and wait for `stop_ || !tasks_.empty()`. If the queue is empty (so stop must be set), return. Otherwise move the front task out and pop. **Outside the scope**, run it.
3. `submit`: build a `shared_ptr<packaged_task<R()>>` from a lambda capturing `f` and the args (§6), get the future, then lock: throw if stopped, push `[task]{ (*task)(); }`. Unlock, `notify_one`, return the future.
4. `shutdown`: lock, return if already stopped, set stop. Unlock, `notify_all`, join all joinable threads.
The test `tasks_can_submit_tasks` deadlocks if you run tasks while holding the lock.

### ex03_spsc_ring (≈40 min)
1. `try_push`: load own `head_` (relaxed) and the other side's `tail_` (acquire). Full if `head - tail == N`. Write `slots_[head & mask_]`, **then** `head_.store(head + 1, release)`.
2. The `T&&` overload: the same with `std::move`.
3. `try_pop`: mirror image. Empty if `head == tail`. Move out, then advance `tail_`.
4. `size_approx`: `head - tail`.
Then try `MODE=release` and read the throughput line. Stretch: cache the other side's index in a non-atomic member and reload it only when the ring looks full or empty.

### ex04_pthreads_c (≈60 min)
1. Spinlock: `test_and_set` in a loop with a spin counter, calling `sched_yield()` every ~64 spins. `unlock` = `clear`. `trylock` = `!test_and_set`.
2. `parallel_histogram`: an array of per-thread job structs (pointer, length, private `uint64_t local[256]`). Chunking per §9. `pthread_create` each, join all, merge the local histograms into `hist`. If a create fails, join the ones that started and return -1.
3. `alternate`: shared struct {mutex, cond, next index, n, out, who}. Each of the 2 threads: lock, then loop { `while (next < n && next % 2 != my_parity) pthread_cond_wait`; if `next >= n`, break; write `out[next] = next`, `who[next] = parity`; `next++`; `pthread_cond_broadcast` }, unlock. Watch the edge cases `n = 0` and `n = 1`: the odd thread must exit, not wait forever.

---

## 12. Interview questions
1. Process vs thread: what's shared, and what's private?
2. What is a data race? Why is `counter++` not thread-safe? How would you detect one?
3. Mutex vs spinlock vs atomic: when do you use each?
4. What are the four conditions for deadlock? How do you prevent it? How do you debug a hung process?
5. Why must a condition variable wait use a predicate loop? What is a lost wakeup?
6. Design a thread-safe bounded blocking queue, including shutdown.
7. Design a thread pool. How do results and exceptions get back to the caller?
8. What is false sharing? How do you detect it (perf c2c) and fix it?
9. How can a single-producer/single-consumer ring be lock-free? What changes with multiple producers?
10. What is the ABA problem?
11. What is priority inversion? How is it solved?
12. What's the difference between lock-free and wait-free?
13. What is RCU, and why do routing tables use it?
14. You have 16 cores but your packet counter update is the bottleneck. What do you do?
15. Walk through `pthread_create` / `pthread_join`. How do you pass per-thread arguments correctly?

**Now start coding:** `make test EX=ex01_bounded_queue`, then `make MODE=tsan test EX=ex01_bounded_queue`.
