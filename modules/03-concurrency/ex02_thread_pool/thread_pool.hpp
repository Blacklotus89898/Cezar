// ex02_thread_pool — fixed worker pool with futures.
//
// Concepts:
//   * std::packaged_task<R()> wraps a callable and owns the promise side of a
//     std::future<R>. Running the task stores the return value — or the thrown
//     exception — into the future. future.get() rethrows it in the caller.
//   * packaged_task is move-only but std::function requires copyable callables,
//     so we hold it through a std::shared_ptr and capture that.
//   * Shutdown protocol: set stop flag under the lock, notify_all, join every
//     worker. Workers exit only when stop is set AND the queue is empty, so all
//     already-submitted work still runs (graceful drain).
//   * Never hold the queue lock while running a task (tasks may submit tasks).
#pragma once

#include <condition_variable>
#include <cstddef>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <queue>
#include <stdexcept>
#include <thread>
#include <tuple>
#include <type_traits>
#include <vector>

class ThreadPool {
public:
    explicit ThreadPool(std::size_t nthreads)
    {
        (void)nthreads; // TODO: start the workers
    }

    ~ThreadPool() { shutdown(); }

    ThreadPool(const ThreadPool &) = delete;
    ThreadPool &operator=(const ThreadPool &) = delete;

    // Queue f(args...) and return a future for its result.
    // Throws std::runtime_error if the pool has been shut down.
    template <typename F, typename... Args>
    auto submit(F &&f, Args &&...args) -> std::future<std::invoke_result_t<F, Args...>>
    {
        using R = std::invoke_result_t<F, Args...>;
        // TODO: wrap in a shared_ptr<packaged_task<R()>>, enqueue a lambda, notify.
        (void)f;
        throw std::runtime_error("TODO submit");
    }

    // Stop accepting work, finish everything queued, join workers. Idempotent.
    void shutdown()
    {
        // TODO
    }

    std::size_t size() const { return workers_.size(); }

private:

    std::vector<std::thread> workers_;
    std::queue<std::function<void()>> tasks_;
    std::mutex mu_;
    std::condition_variable cv_;
    bool stop_ = false;
};
