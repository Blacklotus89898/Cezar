// BoundedQueue: the hand-off between the I/O thread (producer) and the worker pool (consumers).
//
// You built this in the course (modules/03-concurrency/ex01_bounded_queue). Here it's a
// load-bearing part of a real server, so the semantics matter:
//   - BOUNDED: when workers fall behind, push() blocks the I/O thread. It stops reading
//     sockets, kernel receive buffers fill, and TCP flow control slows the clients down.
//     That's end-to-end backpressure instead of unbounded memory growth.
//   - close(): push() fails from then on; pop() keeps returning queued items and returns
//     std::nullopt only when closed AND empty. That's what makes shutdown GRACEFUL: workers
//     drain everything that was accepted, then exit.
#pragma once

#include <condition_variable>
#include <cstddef>
#include <deque>
#include <mutex>
#include <optional>

template <typename T>
class BoundedQueue {
public:
    explicit BoundedQueue(std::size_t capacity) : cap_(capacity ? capacity : 1) {}
    BoundedQueue(const BoundedQueue &) = delete;
    BoundedQueue &operator=(const BoundedQueue &) = delete;

    // Blocks while full. Returns false if the queue is (or becomes) closed.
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

    // Blocks while empty. nullopt only when closed and drained.
    std::optional<T> pop()
    {
        std::unique_lock<std::mutex> lk(mu_);
        not_empty_.wait(lk, [&] { return closed_ || !q_.empty(); });
        if (q_.empty())
            return std::nullopt;
        std::optional<T> out(std::move(q_.front()));
        q_.pop_front();
        lk.unlock();
        not_full_.notify_one();
        return out;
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
    mutable std::mutex mu_;
    std::condition_variable not_full_, not_empty_;
    std::deque<T> q_;
    std::size_t cap_;
    bool closed_ = false;
};
