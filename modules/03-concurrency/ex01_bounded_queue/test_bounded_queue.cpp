#include "bounded_queue.hpp"
#include "test.h"

#include <atomic>
#include <memory>
#include <thread>
#include <vector>

using namespace std::chrono_literals;

TEST(fifo_single_thread)
{
    BoundedQueue<int> q(4);
    CHECK(q.try_push(1));
    CHECK(q.try_push(2));
    CHECK(q.push(3));
    CHECK_EQ(q.size(), 3);
    auto a = q.try_pop(), b = q.pop(), c = q.try_pop(), d = q.try_pop();
    CHECK(a && b && c && !d);
    CHECK_EQ(*a, 1);
    CHECK_EQ(*b, 2);
    CHECK_EQ(*c, 3);
}

TEST(try_push_respects_capacity)
{
    BoundedQueue<int> q(2);
    CHECK(q.try_push(1));
    CHECK(q.try_push(2));
    CHECK(!q.try_push(3));
    CHECK_EQ(q.size(), 2);
}

TEST(move_only_items)
{
    BoundedQueue<std::unique_ptr<int>> q(2);
    CHECK(q.push(std::make_unique<int>(5)));
    auto p = q.pop();
    CHECK(p.has_value() && *p != nullptr);
    if (p && *p)
        CHECK_EQ(**p, 5);
}

TEST(pop_for_times_out)
{
    BoundedQueue<int> q(1);
    auto t0 = std::chrono::steady_clock::now();
    auto r = q.pop_for(50ms);
    auto dt = std::chrono::steady_clock::now() - t0;
    CHECK(!r);
    CHECK(dt >= 45ms);
}

TEST(push_blocks_until_space)
{
    BoundedQueue<int> q(1);
    CHECK(q.push(1));
    std::atomic<bool> pushed{false};
    std::thread producer([&] {
        q.push(2); // must block: queue is full
        pushed = true;
    });
    std::this_thread::sleep_for(50ms);
    bool early = pushed.load();
    auto first = q.pop(); // makes room
    producer.join();
    CHECK(!early);
    CHECK(pushed.load());
    CHECK(first && *first == 1);
    auto second = q.try_pop();
    CHECK(second && *second == 2);
}

TEST(close_wakes_blocked_consumers_and_drains)
{
    BoundedQueue<int> q(8);
    std::atomic<int> nullopts{0};
    std::vector<std::thread> consumers;
    for (int i = 0; i < 4; i++) {
        consumers.emplace_back([&] {
            if (!q.pop())
                nullopts++;
        });
    }
    std::this_thread::sleep_for(30ms); // let them block
    q.close();
    for (auto &t : consumers)
        t.join();
    CHECK_EQ(nullopts.load(), 4);
    CHECK(!q.push(1));

    BoundedQueue<int> q2(8);
    q2.push(10);
    q2.push(11);
    q2.close();
    auto a = q2.pop(), b = q2.pop(), c = q2.pop(); // drain, then nullopt
    CHECK(a && b && !c);
}

TEST(close_wakes_blocked_producer)
{
    BoundedQueue<int> q(1);
    q.push(0);
    std::atomic<int> result{-1};
    std::thread producer([&] { result = q.push(1) ? 1 : 0; });
    std::this_thread::sleep_for(30ms);
    q.close();
    producer.join();
    CHECK_EQ(result.load(), 0);
}

TEST(mpmc_every_item_delivered_exactly_once)
{
    const int P = 4, C = 4, N = 25000;
    BoundedQueue<long> q(64); // small capacity forces lots of blocking
    std::vector<std::atomic<int>> seen(P * N);
    std::atomic<long> sum{0};
    std::vector<std::thread> ts;
    for (int c = 0; c < C; c++) {
        ts.emplace_back([&] {
            while (auto v = q.pop()) {
                seen[*v]++;
                sum += *v;
            }
        });
    }
    std::vector<std::thread> producers;
    for (int p = 0; p < P; p++) {
        producers.emplace_back([&, p] {
            for (int i = 0; i < N; i++)
                q.push((long)p * N + i);
        });
    }
    for (auto &t : producers)
        t.join();
    q.close();
    for (auto &t : ts)
        t.join();
    long total = (long)P * N;
    CHECK_EQ(sum.load(), total * (total - 1) / 2);
    int dup_or_missing = 0;
    for (auto &s : seen)
        dup_or_missing += (s.load() != 1);
    CHECK_EQ(dup_or_missing, 0);
}
