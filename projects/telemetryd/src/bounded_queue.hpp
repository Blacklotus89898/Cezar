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
        (void)item;
        return false; // TODO: wait on not_full_ with a predicate; push; notify not_empty_
    }

    // Blocks while empty. nullopt only when closed and drained.
    std::optional<T> pop()
    {
        return std::nullopt; // TODO: wait on not_empty_; take the front; notify not_full_
    }

    void close()
    {
        // TODO: set closed_ under the lock, then wake EVERY waiter on both condition variables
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
