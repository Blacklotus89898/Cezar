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
        std::unique_lock<std::mutex> lk(mu_);
        not_full_.wait(lk, [&] { return closed_ || q_.size() < cap_; });
        if (closed_)
            return false;
        q_.push_back(std::move(item));
        lk.unlock();
        not_empty_.notify_one();
        return true;
    }

    // Never blocks. Returns false if full or closed.
    bool try_push(T item)
    {
        {
            std::lock_guard<std::mutex> lk(mu_);
            if (closed_ || q_.size() >= cap_)
                return false;
            q_.push_back(std::move(item));
        }
        not_empty_.notify_one();
        return true;
    }

    // Blocks while empty. Returns nullopt only when closed AND drained.
    std::optional<T> pop()
    {
        std::unique_lock<std::mutex> lk(mu_);
        not_empty_.wait(lk, [&] { return closed_ || !q_.empty(); });
        return take_locked(lk);
    }

    std::optional<T> try_pop()
    {
        std::unique_lock<std::mutex> lk(mu_);
        return take_locked(lk);
    }

    // Like pop() but gives up after `timeout`.
    template <typename Rep, typename Period>
    std::optional<T> pop_for(std::chrono::duration<Rep, Period> timeout)
    {
        std::unique_lock<std::mutex> lk(mu_);
        not_empty_.wait_for(lk, timeout, [&] { return closed_ || !q_.empty(); });
        return take_locked(lk);
    }

    void close()
    {
        {
            std::lock_guard<std::mutex> lk(mu_);
            closed_ = true;
        }
        not_full_.notify_all();
        not_empty_.notify_all();
    }

    std::size_t size() const
    {
        std::lock_guard<std::mutex> lk(mu_);
        return q_.size();
    }

private:
    std::optional<T> take_locked(std::unique_lock<std::mutex> &lk)
    {
        if (q_.empty())
            return std::nullopt;
        std::optional<T> out(std::move(q_.front()));
        q_.pop_front();
        lk.unlock();
        not_full_.notify_one();
        return out;
    }

    mutable std::mutex mu_;
    std::condition_variable not_full_, not_empty_;
    std::deque<T> q_;
    std::size_t cap_;
    bool closed_ = false;
};
