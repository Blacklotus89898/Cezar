// ex01_bounded_queue — the blocking producer/consumer queue (MPMC).
//
// Every control-plane daemon has one of these between threads. The skills:
//
//   * A condition variable is always used WITH a mutex and a PREDICATE.
//     `cv.wait(lock, pred)` re-checks pred after every wakeup because of
//     spurious wakeups and because another thread may have won the race.
//   * Two condvars: producers wait on not_full, consumers wait on not_empty.
//   * Backpressure: a bounded queue blocks fast producers instead of eating RAM.
//   * Shutdown: close() wakes EVERYONE (notify_all). After close, push fails,
//     pop keeps draining remaining items and then returns std::nullopt.
//   * Notify after changing state. (Notifying while holding the lock is correct;
//     unlocking first just avoids a wake-then-block hop.)
#pragma once

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <mutex>
#include <optional>

template <typename T>
class BoundedQueue {
public:
    explicit BoundedQueue(std::size_t capacity) : cap_(capacity) {}

    BoundedQueue(const BoundedQueue &) = delete;
    BoundedQueue &operator=(const BoundedQueue &) = delete;

    // Blocks while full. Returns false (and drops nothing) if the queue is closed.
    bool push(T item)
    {
        (void)item;
        return false; // TODO
    }

    // Never blocks. Returns false if full or closed.
    bool try_push(T item)
    {
        (void)item;
        return false; // TODO
    }

    // Blocks while empty. Returns nullopt only when closed AND drained.
    std::optional<T> pop()
    {
        return std::nullopt; // TODO
    }

    std::optional<T> try_pop()
    {
        return std::nullopt; // TODO
    }

    // Like pop() but gives up after `timeout`.
    template <typename Rep, typename Period>
    std::optional<T> pop_for(std::chrono::duration<Rep, Period> timeout)
    {
        (void)timeout;
        return std::nullopt; // TODO: wait_for with a predicate
    }

    void close()
    {
        // TODO
    }

    std::size_t size() const
    {
        std::lock_guard<std::mutex> lk(mu_);
        return q_.size();
    }

private:

    mutable std::mutex mu_;
    std::condition_variable not_full_, not_empty_;
    std::deque<T> q_;
    std::size_t cap_;
    bool closed_ = false;
};
