#include "flat_hash_map.hpp"
#include "test.h"

#include <chrono>
#include <cstdio>
#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <unordered_map>

namespace {

// Dereference a returned pointer. Throws (failing the test) instead of crashing on nullptr.
template <typename T>
T &deref(T *p)
{
    if (!p)
        throw std::runtime_error("unexpected nullptr");
    return *p;
}

// Worst possible hash: everything collides. Correctness must not depend on hashing well.
struct ConstantHash {
    std::size_t operator()(int) const noexcept { return 42; }
};

bool is_pow2(std::size_t n) { return n && !(n & (n - 1)); }

} // namespace

TEST(starts_empty_without_allocating)
{
    FlatHashMap<int, int> m;
    CHECK_EQ(m.size(), 0);
    CHECK(m.empty());
    CHECK_EQ(m.capacity(), 0);
    CHECK(m.find(1) == nullptr);
    CHECK(!m.contains(1));
    CHECK(!m.erase(1));
}

TEST(insert_find)
{
    FlatHashMap<std::string, int> m;
    CHECK(m.insert("ssh", 22));
    CHECK(m.insert("bgp", 179));
    CHECK_EQ(m.size(), 2);
    CHECK(m.capacity() >= 8);
    CHECK(is_pow2(m.capacity()));
    CHECK(m.find("ssh") != nullptr);
    CHECK_EQ(deref(m.find("ssh")), 22);
    CHECK_EQ(deref(m.find("bgp")), 179);
    CHECK(m.find("http") == nullptr);
    CHECK(m.contains("bgp"));
}

TEST(insert_does_not_overwrite)
{
    FlatHashMap<int, std::string> m;
    CHECK(m.insert(1, "first"));
    CHECK(!m.insert(1, "second"));
    CHECK_EQ(m.size(), 1);
    CHECK(deref(m.find(1)) == "first");
}

TEST(subscript_inserts_default)
{
    FlatHashMap<std::string, int> m;
    m["a"] += 5;
    m["a"] += 1;
    m["b"];
    CHECK_EQ(m.size(), 2);
    CHECK_EQ(m["a"], 6);
    CHECK_EQ(m["b"], 0);
}

TEST(erase_and_reinsert)
{
    FlatHashMap<int, int> m;
    for (int i = 0; i < 6; ++i)
        m.insert(i, i * i);
    CHECK(m.erase(3));
    CHECK(!m.erase(3));
    CHECK_EQ(m.size(), 5);
    CHECK(m.find(3) == nullptr);
    CHECK_EQ(deref(m.find(4)), 16);
    CHECK(m.insert(3, 99));
    CHECK_EQ(deref(m.find(3)), 99);
    CHECK_EQ(m.size(), 6);
}

TEST(tombstone_keeps_later_keys_reachable)
{
    // All keys share one probe chain: 10 -> 20 -> 30.
    FlatHashMap<int, int, ConstantHash> m;
    m.insert(10, 1);
    m.insert(20, 2);
    m.insert(30, 3);
    CHECK(m.erase(20)); // a hole in the middle of the chain
    CHECK(m.find(30) != nullptr); // lookup must probe past the tombstone
    CHECK_EQ(deref(m.find(30)), 3);
    CHECK(!m.insert(30, 333)); // must find the existing 30, not reuse the tombstone
    CHECK_EQ(deref(m.find(30)), 3);
    CHECK_EQ(m.size(), 2);
}

TEST(all_collisions_still_correct)
{
    FlatHashMap<int, int, ConstantHash> m;
    for (int i = 0; i < 200; ++i)
        CHECK(m.insert(i, -i));
    CHECK_EQ(m.size(), 200);
    for (int i = 0; i < 200; i += 2)
        CHECK(m.erase(i));
    for (int i = 0; i < 200; ++i) {
        if (i % 2)
            CHECK(m.find(i) && deref(m.find(i)) == -i);
        else
            CHECK(m.find(i) == nullptr);
    }
}

TEST(growth_keeps_elements_and_load_factor)
{
    FlatHashMap<int, int> m;
    for (int i = 0; i < 10000; ++i) {
        CHECK(m.insert(i * 7, i));
        CHECK(is_pow2(m.capacity()));
        CHECK(m.size() * 4 <= m.capacity() * 3);
    }
    for (int i = 0; i < 10000; ++i)
        CHECK(m.find(i * 7) && deref(m.find(i * 7)) == i);
    CHECK(m.find(3) == nullptr);
}

TEST(bits_are_mixed)
{
    // Multiples of 1024 all have identical low bits. Without mixing, a 16384-slot
    // table would put them in a handful of long clusters.
    FlatHashMap<std::uint64_t, int> m;
    for (std::uint64_t i = 0; i < 5000; ++i)
        m.insert(i << 10, 0);
    CHECK(m.max_probe_length() < 64);
}

TEST(reserve_prevents_rehash)
{
    FlatHashMap<int, int> m;
    m.reserve(1000);
    std::size_t cap = m.capacity();
    CHECK(cap >= 1000);
    CHECK(is_pow2(cap));
    for (int i = 0; i < 1000; ++i)
        m.insert(i, i);
    CHECK_EQ(m.capacity(), cap);
    m.reserve(10); // never shrinks
    CHECK_EQ(m.capacity(), cap);
}

TEST(churn_does_not_grow_or_hang)
{
    FlatHashMap<int, int> m;
    for (int i = 0; i < 100; ++i)
        m.insert(i, i);
    std::size_t cap = m.capacity();
    // Steady size 100, but 200k distinct keys pass through: tombstones everywhere.
    for (int i = 100; i < 200100; ++i) {
        CHECK(m.erase(i - 100));
        CHECK(m.insert(i, i));
    }
    CHECK_EQ(m.size(), 100);
    CHECK(m.capacity() <= cap * 2);
    for (int i = 200000; i < 200100; ++i)
        CHECK(m.find(i) && deref(m.find(i)) == i);
    CHECK(m.find(5) == nullptr); // a miss must terminate too
}

TEST(clear)
{
    FlatHashMap<int, std::string> m;
    for (int i = 0; i < 50; ++i)
        m.insert(i, std::to_string(i));
    std::size_t cap = m.capacity();
    m.clear();
    CHECK_EQ(m.size(), 0);
    CHECK_EQ(m.capacity(), cap);
    CHECK(m.find(7) == nullptr);
    CHECK(m.insert(7, "seven"));
    CHECK(deref(m.find(7)) == "seven");
}

TEST(move_only_values)
{
    FlatHashMap<int, std::unique_ptr<int>> m;
    for (int i = 0; i < 100; ++i)
        m.insert(i, std::make_unique<int>(i)); // forces several rehashes
    CHECK_EQ(*deref(m.find(64)), 64);
    CHECK(m.erase(64));
}

TEST(for_each_visits_all_once)
{
    FlatHashMap<int, int> m;
    for (int i = 1; i <= 100; ++i)
        m.insert(i, i);
    m.erase(50);
    long sum = 0, count = 0;
    m.for_each([&](const int &k, int &v) {
        sum += k;
        ++count;
        v = 0;
    });
    CHECK_EQ(count, 99);
    CHECK_EQ(sum, 5050 - 50);
    CHECK_EQ(deref(m.find(1)), 0);
}

TEST(matches_unordered_map)
{
    std::mt19937 rng(2024);
    FlatHashMap<int, int> m;
    std::unordered_map<int, int> ref;
    for (int step = 0; step < 200000; ++step) {
        int key = static_cast<int>(rng() % 5000);
        switch (rng() % 4) {
        case 0:
        case 1: {
            int val = static_cast<int>(rng());
            CHECK_EQ(m.insert(key, val), ref.emplace(key, val).second);
            break;
        }
        case 2:
            CHECK_EQ(m.erase(key), ref.erase(key) == 1);
            break;
        default: {
            auto it = ref.find(key);
            int *got = m.find(key);
            CHECK_EQ(got != nullptr, it != ref.end());
            if (got)
                CHECK_EQ(*got, it->second);
        }
        }
        CHECK_EQ(m.size(), ref.size());
    }
}

TEST(benchmark_vs_unordered_map)
{
    // Informational only (run with MODE=release for meaningful numbers).
    const int n = 200000;
    std::vector<int> keys(n);
    std::mt19937 rng(7);
    for (auto &k : keys)
        k = static_cast<int>(rng());

    auto time_it = [](auto &&fn) {
        auto t0 = std::chrono::steady_clock::now();
        fn();
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    };
    long hits_flat = 0, hits_std = 0;
    FlatHashMap<int, int> flat;
    std::unordered_map<int, int> node;
    double t_flat = time_it([&] {
        flat.reserve(n);
        for (int k : keys) flat.insert(k, k);
        for (int k : keys) hits_flat += flat.find(k) != nullptr;
    });
    double t_std = time_it([&] {
        node.reserve(n);
        for (int k : keys) node.emplace(k, k);
        for (int k : keys) hits_std += node.find(k) != node.end();
    });
    std::printf("    flat: %.1f ms   unordered_map: %.1f ms   (%d inserts + lookups)\n", t_flat, t_std, n);
    CHECK_EQ(hits_flat, hits_std);
}
