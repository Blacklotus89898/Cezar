#include "thread_pool.hpp"
#include "test.h"

#include <atomic>
#include <chrono>
#include <set>
#include <string>

using namespace std::chrono_literals;

TEST(returns_values_through_futures)
{
    ThreadPool pool(4);
    auto f1 = pool.submit([] { return 6 * 7; });
    auto f2 = pool.submit([](int a, int b) { return a + b; }, 40, 2);
    auto f3 = pool.submit([](std::string s) { return s + "!"; }, std::string("hi"));
    CHECK_EQ(f1.get(), 42);
    CHECK_EQ(f2.get(), 42);
    // Not CHECK_STREQ(f3.get().c_str(), ...): that temporary string dies at the end of
    // the full-expression, leaving a dangling pointer. (ASan caught exactly this.)
    std::string s3 = f3.get();
    CHECK_STREQ(s3.c_str(), "hi!");
}

TEST(runs_in_parallel)
{
    ThreadPool pool(8);
    auto t0 = std::chrono::steady_clock::now();
    std::vector<std::future<void>> fs;
    for (int i = 0; i < 8; i++)
        fs.push_back(pool.submit([] { std::this_thread::sleep_for(100ms); }));
    for (auto &f : fs)
        f.get();
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
    CHECK(ms < 500); // serial would be 800ms
}

TEST(uses_multiple_threads)
{
    ThreadPool pool(4);
    std::mutex m;
    std::set<std::thread::id> ids;
    std::vector<std::future<void>> fs;
    for (int i = 0; i < 16; i++) {
        fs.push_back(pool.submit([&] {
            std::this_thread::sleep_for(10ms);
            std::lock_guard<std::mutex> lk(m);
            ids.insert(std::this_thread::get_id());
        }));
    }
    for (auto &f : fs)
        f.get();
    CHECK(ids.size() > 1);
    CHECK(ids.count(std::this_thread::get_id()) == 0);
}

TEST(exceptions_propagate_to_future)
{
    ThreadPool pool(2);
    auto f = pool.submit([]() -> int { throw std::logic_error("bad route"); });
    bool caught = false;
    try {
        f.get();
    } catch (const std::logic_error &e) {
        caught = std::string(e.what()) == "bad route";
    }
    CHECK(caught);
    CHECK_EQ(pool.submit([] { return 1; }).get(), 1); // pool still healthy
}

TEST(shutdown_drains_queue)
{
    std::atomic<int> done{0};
    {
        ThreadPool pool(2);
        for (int i = 0; i < 100; i++)
            pool.submit([&] {
                std::this_thread::sleep_for(1ms);
                done++;
            });
    } // destructor: must run all 100 before returning
    CHECK_EQ(done.load(), 100);
}

TEST(submit_after_shutdown_throws)
{
    ThreadPool pool(1);
    pool.shutdown();
    pool.shutdown(); // idempotent
    bool threw = false;
    try {
        pool.submit([] {});
    } catch (const std::runtime_error &) {
        threw = true;
    }
    CHECK(threw);
}

TEST(tasks_can_submit_tasks)
{
    ThreadPool pool(1); // a single worker makes lock-held-while-running deadlock obvious
    auto outer = pool.submit([&pool] {
        auto inner = pool.submit([] { return 5; });
        return inner; // return the future; don't block the only worker on it
    });
    auto inner = outer.get();
    CHECK(inner.wait_for(2s) == std::future_status::ready);
    CHECK_EQ(inner.get(), 5);
}

TEST(many_small_tasks)
{
    ThreadPool pool(std::thread::hardware_concurrency());
    std::vector<std::future<long>> fs;
    for (long i = 0; i < 20000; i++)
        fs.push_back(pool.submit([i] { return i * 2; }));
    long sum = 0;
    for (auto &f : fs)
        sum += f.get();
    CHECK_EQ(sum, 20000L * 19999L);
}
