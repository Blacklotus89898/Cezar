#include "metrics.hpp"
#include "test.h"

#include <string>
#include <thread>
#include <vector>

TEST(aggregates_one_metric)
{
    MetricsStore m;
    m.record("cpu", 3.0);
    m.record("cpu", -1.0);
    m.record("cpu", 7.0);
    auto s = m.snapshot();
    CHECK_EQ(s.size(), 1);
    if (s.size() != 1)
        return;
    CHECK_STREQ(s[0].name.c_str(), "cpu");
    CHECK_EQ(s[0].count, 3);
    CHECK(s[0].sum == 9.0);
    CHECK(s[0].min == -1.0);
    CHECK(s[0].max == 7.0);
    CHECK(s[0].mean() == 3.0);
}

TEST(first_sample_sets_min_and_max)
{
    MetricsStore m;
    m.record("temp", 55.5); // a naive min initialised to 0 would report min=0 here
    auto s = m.snapshot();
    CHECK_EQ(s.size(), 1);
    if (s.size() == 1) {
        CHECK(s[0].min == 55.5);
        CHECK(s[0].max == 55.5);
    }
}

TEST(snapshot_is_sorted_and_complete)
{
    MetricsStore m;
    const char *names[] = {"zeta", "alpha", "mem.free", "cpu.load", "beta"};
    for (const char *n : names)
        m.record(n, 1.0);
    auto s = m.snapshot();
    CHECK_EQ(s.size(), 5);
    CHECK_EQ(m.size(), 5);
    for (std::size_t i = 1; i < s.size(); i++)
        CHECK(s[i - 1].name < s[i].name);
    if (s.size() == 5)
        CHECK_STREQ(s[0].name.c_str(), "alpha");
}

TEST(concurrent_records_are_exact)
{
    const int T = 8, PER = 50000, NAMES = 100;
    MetricsStore m;
    std::vector<std::thread> ts;
    for (int t = 0; t < T; t++)
        ts.emplace_back([&, t] {
            for (int i = 0; i < PER; i++)
                m.record("m" + std::to_string((t + i) % NAMES), 1.0);
        });
    for (auto &th : ts)
        th.join();
    auto s = m.snapshot();
    CHECK_EQ(s.size(), NAMES);
    std::uint64_t total = 0;
    for (const auto &e : s) {
        total += e.count;
        CHECK(e.sum == static_cast<double>(e.count));
    }
    CHECK_EQ(total, static_cast<std::uint64_t>(T) * PER);
}
