#include "bounded_queue.hpp"
#include "test.h"

#include <atomic>
#include <chrono>
#include <string>
#include <thread>
#include <vector>

using namespace std::chrono_literals;

TEST(fifo_order)
{
    BoundedQueue<int> q(4);
    CHECK(q.push(1));
    CHECK(q.push(2));
    CHECK(q.push(3));
    CHECK_EQ(q.size(), 3);
    auto a = q.pop(), b = q.pop(), c = q.pop();
    CHECK(a && b && c);
    CHECK_EQ(*a, 1);
    CHECK_EQ(*b, 2);
    CHECK_EQ(*c, 3);
}

TEST(push_blocks_when_full)
{
    BoundedQueue<int> q(1);
    CHECK(q.push(1));
    std::atomic<bool> pushed{false};
    std::thread t([&] {
        q.push(2);
        pushed = true;
    });
    std::this_thread::sleep_for(50ms);
    bool early = pushed.load();
    auto first = q.pop();
    t.join();
    CHECK(!early);
    CHECK(first && *first == 1);
    auto second = q.pop();
    CHECK(second && *second == 2);
}

TEST(close_drains_then_returns_nullopt)
{
    BoundedQueue<std::string> q(8);
    q.push("a");
    q.push("b");
    q.close();
    CHECK(!q.push("c"));
    auto a = q.pop(), b = q.pop(), c = q.pop();
    CHECK(a && b && !c);
}

TEST(close_wakes_blocked_threads)
{
    BoundedQueue<int> empty(4), full(1);
    full.push(0);
    std::atomic<int> woke{0};
    std::thread consumer([&] { if (!empty.pop()) woke++; });
    std::thread producer([&] { if (!full.push(1)) woke++; });
    std::this_thread::sleep_for(50ms);
    empty.close();
    full.close();
    consumer.join();
    producer.join();
    CHECK_EQ(woke.load(), 2);
}

TEST(mpmc_exactly_once)
{
    const int P = 4, C = 4, N = 20000;
    BoundedQueue<long> q(64);
    std::atomic<long> sum{0}, count{0};
    std::vector<std::thread> consumers, producers;
    for (int i = 0; i < C; i++)
        consumers.emplace_back([&] {
            while (auto v = q.pop()) {
                sum += *v;
                count++;
            }
        });
    for (int p = 0; p < P; p++)
        producers.emplace_back([&, p] {
            for (int i = 0; i < N; i++)
                q.push(static_cast<long>(p) * N + i);
        });
    for (auto &t : producers)
        t.join();
    q.close();
    for (auto &t : consumers)
        t.join();
    long total = static_cast<long>(P) * N;
    CHECK_EQ(count.load(), total);
    CHECK_EQ(sum.load(), total * (total - 1) / 2);
}
