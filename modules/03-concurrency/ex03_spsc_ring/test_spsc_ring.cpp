#include "spsc_ring.hpp"
#include "test.h"

#include <chrono>
#include <cstdio>
#include <memory>
#include <thread>

TEST(layout_avoids_false_sharing)
{
    CHECK_EQ(alignof(SpscRing<int, 8>) % kCacheLine, 0);
    CHECK(sizeof(SpscRing<int, 8>) >= 3 * kCacheLine);
}

TEST(empty_and_full)
{
    SpscRing<int, 4> r;
    int v = -1;
    CHECK(!r.try_pop(v));
    for (int i = 0; i < 4; i++)
        CHECK(r.try_push(i));
    CHECK(!r.try_push(99)); // all N slots usable, then full
    CHECK_EQ(r.size_approx(), 4);
    for (int i = 0; i < 4; i++) {
        CHECK(r.try_pop(v));
        CHECK_EQ(v, i);
    }
    CHECK(!r.try_pop(v));
    CHECK_EQ(r.size_approx(), 0);
}

TEST(wraps_many_times)
{
    SpscRing<int, 8> r;
    int v;
    for (int i = 0; i < 1000; i++) {
        CHECK(r.try_push(i));
        CHECK(r.try_push(i + 1));
        CHECK(r.try_pop(v));
        CHECK_EQ(v, i);
        CHECK(r.try_pop(v));
        CHECK_EQ(v, i + 1);
    }
}

TEST(move_only_payload)
{
    SpscRing<std::unique_ptr<int>, 2> r;
    CHECK(r.try_push(std::make_unique<int>(3)));
    std::unique_ptr<int> out;
    CHECK(r.try_pop(out));
    CHECK(out != nullptr);
    if (out)
        CHECK_EQ(*out, 3);
}

TEST(two_threads_preserve_order_and_count)
{
    static SpscRing<std::uint64_t, 1024> r; // static: large object, keep it off the stack
#ifdef __SANITIZE_THREAD__
    const std::uint64_t N = 200000; // TSan is ~10x slower
#else
    const std::uint64_t N = 2000000;
#endif
    std::uint64_t errors = 0, received = 0;

    auto t0 = std::chrono::steady_clock::now();
    auto too_long = [t0] { return std::chrono::steady_clock::now() - t0 > std::chrono::seconds(30); };
    std::thread consumer([&] {
        std::uint64_t expect = 0, v;
        while (expect < N) {
            if (r.try_pop(v)) {
                if (v != expect)
                    errors++;
                expect++;
                received++;
            } else {
                if (too_long())
                    break; // unimplemented stub: don't hang forever
                std::this_thread::yield();
            }
        }
    });
    std::thread producer([&] {
        for (std::uint64_t i = 0; i < N;) {
            if (r.try_push(i))
                i++;
            else if (too_long())
                break;
            else
                std::this_thread::yield();
        }
    });
    producer.join();
    consumer.join();
    double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::printf("    %.1f M items/s (build with MODE=release for real numbers)\n", N / secs / 1e6);
    CHECK_EQ(received, N);
    CHECK_EQ(errors, 0);
}
