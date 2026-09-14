#include "lru_cache.hpp"
#include "test.h"

#include <memory>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

// Dereference a returned pointer. Throws (failing the test) instead of crashing on nullptr.
template <typename T>
T &deref(T *p)
{
    if (!p)
        throw std::runtime_error("unexpected nullptr");
    return *p;
}

struct CopyCounter {
    static int copies;
    int v = 0;
    CopyCounter() = default;
    explicit CopyCounter(int x) : v(x) {}
    CopyCounter(const CopyCounter &o) : v(o.v) { ++copies; }
    CopyCounter(CopyCounter &&o) noexcept : v(o.v) {}
    CopyCounter &operator=(const CopyCounter &o)
    {
        v = o.v;
        ++copies;
        return *this;
    }
    CopyCounter &operator=(CopyCounter &&o) noexcept
    {
        v = o.v;
        return *this;
    }
};
int CopyCounter::copies = 0;

bool keys_are(const std::vector<int> &got, std::initializer_list<int> want)
{
    return got == std::vector<int>(want);
}

} // namespace

TEST(empty_cache)
{
    LruCache<int, int> c(3);
    CHECK_EQ(c.size(), 0);
    CHECK_EQ(c.capacity(), 3);
    CHECK(c.get(1) == nullptr);
    CHECK(c.peek(1) == nullptr);
    CHECK(!c.erase(1));
}

TEST(put_get)
{
    LruCache<std::string, int> c(2);
    c.put("ssh", 22);
    c.put("bgp", 179);
    CHECK_EQ(c.size(), 2);
    CHECK(c.get("ssh") != nullptr);
    CHECK_EQ(deref(c.get("ssh")), 22);
    CHECK_EQ(deref(c.get("bgp")), 179);
    CHECK(c.get("http") == nullptr);
}

TEST(evicts_least_recently_used)
{
    LruCache<int, int> c(2);
    c.put(1, 10);
    c.put(2, 20);
    CHECK(c.get(1)); // 1 is now MRU, 2 is LRU
    c.put(3, 30);    // evicts 2
    CHECK(c.get(2) == nullptr);
    CHECK_EQ(deref(c.get(1)), 10);
    CHECK_EQ(deref(c.get(3)), 30);
    CHECK_EQ(c.size(), 2);
}

TEST(recency_order)
{
    LruCache<int, int> c(4);
    for (int i = 1; i <= 4; ++i)
        c.put(i, i);
    CHECK(keys_are(c.keys(), {4, 3, 2, 1}));
    c.get(2);
    CHECK(keys_are(c.keys(), {2, 4, 3, 1}));
    c.put(3, 33); // overwrite also refreshes
    CHECK(keys_are(c.keys(), {3, 2, 4, 1}));
    c.get(1);
    CHECK(keys_are(c.keys(), {1, 3, 2, 4}));
}

TEST(peek_does_not_refresh)
{
    LruCache<int, int> c(2);
    c.put(1, 1);
    c.put(2, 2);
    const LruCache<int, int> &cref = c;
    CHECK(cref.peek(1) != nullptr);
    CHECK_EQ(deref(cref.peek(1)), 1);
    c.put(3, 3); // 1 is still LRU
    CHECK(c.peek(1) == nullptr);
    CHECK(c.peek(2) != nullptr);
}

TEST(overwrite_does_not_grow)
{
    LruCache<int, int> c(2);
    c.put(1, 1);
    c.put(1, 100);
    c.put(1, 1000);
    CHECK_EQ(c.size(), 1);
    CHECK_EQ(deref(c.get(1)), 1000);
}

TEST(erase)
{
    LruCache<int, int> c(3);
    c.put(1, 1);
    c.put(2, 2);
    c.put(3, 3);
    CHECK(c.erase(2));
    CHECK(!c.erase(2));
    CHECK_EQ(c.size(), 2);
    CHECK(keys_are(c.keys(), {3, 1}));
    c.put(4, 4);
    c.put(5, 5); // evicts 1
    CHECK(keys_are(c.keys(), {5, 4, 3}));
}

TEST(pointers_stay_valid_across_other_operations)
{
    LruCache<int, std::string> c(100);
    c.put(7, "seven");
    std::string *p = c.get(7);
    for (int i = 0; i < 99; ++i)
        c.put(100 + i, std::to_string(i)); // rehashes the map, grows the list
    for (int i = 0; i < 50; ++i)
        c.get(100 + i);
    CHECK(c.peek(7) == p);
    CHECK(deref(p) == "seven");
}

TEST(on_evict_called_with_victim)
{
    std::vector<std::pair<int, std::string>> evicted;
    LruCache<int, std::string> c(2, [&](const int &k, std::string &v) {
        evicted.emplace_back(k, v);
    });
    c.put(1, "a");
    c.put(2, "b");
    c.put(1, "a2");
    CHECK(evicted.empty()); // overwrite is not eviction
    c.put(3, "c");
    CHECK_EQ(evicted.size(), 1);
    CHECK_EQ(evicted[0].first, 2);
    CHECK(evicted[0].second == "b");
    c.erase(1);
    CHECK_EQ(evicted.size(), 1); // erase is not eviction
}

TEST(capacity_zero_stores_nothing)
{
    int calls = 0;
    LruCache<int, int> c(0, [&](const int &, int &) { ++calls; });
    c.put(1, 1);
    CHECK_EQ(c.size(), 0);
    CHECK(c.get(1) == nullptr);
    CHECK_EQ(calls, 0);
}

TEST(move_only_values)
{
    LruCache<int, std::unique_ptr<int>> c(2);
    c.put(1, std::make_unique<int>(10));
    c.put(2, std::make_unique<int>(20));
    c.put(1, std::make_unique<int>(11));
    c.put(3, std::make_unique<int>(30));
    CHECK(c.get(2) == nullptr);
    CHECK_EQ(*deref(c.get(1)), 11);
    CHECK_EQ(*deref(c.get(3)), 30);
}

TEST(never_copies_values)
{
    CopyCounter::copies = 0;
    LruCache<int, CopyCounter> c(3);
    for (int i = 0; i < 20; ++i) {
        c.put(i % 5, CopyCounter(i));
        c.get(i % 3);
    }
    CHECK_EQ(CopyCounter::copies, 0);
}

TEST(matches_reference_model)
{
    // Brute-force model: a vector in MRU order.
    std::mt19937 rng(12345);
    const std::size_t cap = 8;
    LruCache<int, int> c(cap);
    std::vector<std::pair<int, int>> model;

    for (int step = 0; step < 20000; ++step) {
        int key = static_cast<int>(rng() % 16);
        int op = static_cast<int>(rng() % 3);
        auto mit = model.begin();
        while (mit != model.end() && mit->first != key)
            ++mit;

        if (op == 0) {
            int val = static_cast<int>(rng());
            c.put(key, val);
            if (mit != model.end())
                model.erase(mit);
            model.insert(model.begin(), {key, val});
            if (model.size() > cap)
                model.pop_back();
        } else if (op == 1) {
            int *got = c.get(key);
            if (mit == model.end()) {
                CHECK(got == nullptr);
            } else {
                CHECK(got != nullptr);
                CHECK_EQ(*got, mit->second);
                auto kv = *mit;
                model.erase(mit);
                model.insert(model.begin(), kv);
            }
        } else {
            bool had = mit != model.end();
            CHECK_EQ(c.erase(key), had);
            if (had)
                model.erase(mit);
        }
        CHECK_EQ(c.size(), model.size());
    }
    std::vector<int> want;
    for (auto &kv : model)
        want.push_back(kv.first);
    CHECK((c.keys() == want));
}
