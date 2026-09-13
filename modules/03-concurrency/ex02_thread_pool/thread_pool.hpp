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
        if (nthreads == 0)
            nthreads = 1;
        workers_.reserve(nthreads);
        for (std::size_t i = 0; i < nthreads; i++)
            workers_.emplace_back([this] { worker_loop(); });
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
        // Capture the callable and arguments by value (moved in), so move-only
        // arguments work and nothing dangles once submit() returns.
        auto task = std::make_shared<std::packaged_task<R()>>(
            [fn = std::forward<F>(f), tup = std::make_tuple(std::forward<Args>(args)...)]() mutable {
                return std::apply(std::move(fn), std::move(tup));
            });
        std::future<R> fut = task->get_future();
        {
            std::lock_guard<std::mutex> lk(mu_);
            if (stop_)
                throw std::runtime_error("submit on stopped ThreadPool");
            tasks_.emplace([task] { (*task)(); });
        }
        cv_.notify_one();
        return fut;
    }

    // Stop accepting work, finish everything queued, join workers. Idempotent.
    void shutdown()
    {
        {
            std::lock_guard<std::mutex> lk(mu_);
            if (stop_)
                return;
            stop_ = true;
        }
        cv_.notify_all();
        for (auto &w : workers_) {
            if (w.joinable())
                w.join();
        }
    }

    std::size_t size() const { return workers_.size(); }

private:
    void worker_loop()
    {
        for (;;) {
            std::function<void()> job;
            {
                std::unique_lock<std::mutex> lk(mu_);
                cv_.wait(lk, [this] { return stop_ || !tasks_.empty(); });
                if (tasks_.empty())
                    return; // stop_ && drained
                job = std::move(tasks_.front());
                tasks_.pop();
            }
            job(); // lock released: a task may call submit()
        }
    }

    std::vector<std::thread> workers_;
    std::queue<std::function<void()>> tasks_;
    std::mutex mu_;
    std::condition_variable cv_;
    bool stop_ = false;
};
