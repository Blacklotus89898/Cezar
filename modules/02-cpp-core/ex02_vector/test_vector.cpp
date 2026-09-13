#include "vector.hpp"
#include "test.h"

#include <memory>
#include <string>

namespace {

// Counts every special member call so tests can see exactly what the vector did.
struct Probe {
    static int alive, copies, moves;
    static void zero() { alive = copies = moves = 0; }
    int v;
    Probe(int x = 0) : v(x) { ++alive; }
    Probe(const Probe &o) : v(o.v) { ++alive; ++copies; }
    Probe(Probe &&o) noexcept : v(o.v) { ++alive; ++moves; o.v = -1; }
    Probe &operator=(const Probe &o) { v = o.v; ++copies; return *this; }
    Probe &operator=(Probe &&o) noexcept { v = o.v; ++moves; return *this; }
    ~Probe() { --alive; }
};
int Probe::alive, Probe::copies, Probe::moves;

// Move ctor NOT noexcept → reallocation must copy instead.
struct ThrowingMove {
    static int copies;
    int v;
    ThrowingMove(int x) : v(x) {}
    ThrowingMove(const ThrowingMove &o) : v(o.v) { ++copies; }
    ThrowingMove(ThrowingMove &&o) : v(o.v) {}
};
int ThrowingMove::copies;

// Throws on the Nth copy, to test exception safety.
struct Bomb {
    static int countdown, alive;
    int v;
    Bomb(int x) : v(x) { ++alive; }
    Bomb(const Bomb &o) : v(o.v)
    {
        if (--countdown == 0)
            throw std::runtime_error("boom");
        ++alive;
    }
    ~Bomb() { --alive; }
};
int Bomb::countdown, Bomb::alive;

} // namespace

TEST(no_default_construction_of_capacity)
{
    Probe::zero();
    {
        Vector<Probe> v;
        v.reserve(100);
        CHECK(v.capacity() >= 100);
        CHECK_EQ(v.size(), 0);
        CHECK_EQ(Probe::alive, 0); // raw storage only
    }
}

TEST(push_back_and_growth)
{
    Probe::zero();
    {
        Vector<Probe> v;
        for (int i = 0; i < 1000; i++)
            v.push_back(Probe(i));
        CHECK_EQ(v.size(), 1000);
        CHECK(v.capacity() >= 1000);
        CHECK_EQ(Probe::copies, 0); // noexcept move → never copies
        int sum = 0;
        for (const Probe &p : v)
            sum += p.v;
        CHECK_EQ(sum, 999 * 1000 / 2);
        CHECK_EQ(Probe::alive, 1000);
    }
    CHECK_EQ(Probe::alive, 0);
}

TEST(amortised_growth_is_geometric)
{
    Vector<int> v;
    int reallocs = 0;
    std::size_t cap = v.capacity();
    for (int i = 0; i < 100000; i++) {
        v.push_back(i);
        if (v.capacity() != cap) {
            reallocs++;
            cap = v.capacity();
        }
    }
    CHECK(reallocs > 0 && reallocs < 40);
}

TEST(emplace_and_pop)
{
    Probe::zero();
    Vector<Probe> v;
    v.reserve(4);   // no reallocation below, so nothing needs moving
    v.emplace_back(7);
    CHECK_EQ(Probe::copies + Probe::moves, 0); // constructed in place
    v.emplace_back(8);
    v.pop_back();
    CHECK_EQ(v.size(), 1);
    CHECK_EQ(Probe::alive, 1);
    CHECK_EQ(v[0].v, 7);
}

TEST(copy_is_deep)
{
    Vector<std::string> a;
    a.push_back("alpha");
    a.push_back("beta");
    Vector<std::string> b(a);
    b[0] = "changed";
    CHECK_EQ(b.size(), 2);
    CHECK_STREQ(a[0].c_str(), "alpha");
    CHECK_STREQ(b[0].c_str(), "changed");
    Vector<std::string> c;
    c = a;
    c = c; // self-assignment
    CHECK_EQ(c.size(), 2);
    if (c.size() == 2)
        CHECK_STREQ(c[1].c_str(), "beta");
}

TEST(move_steals_buffer)
{
    Probe::zero();
    Vector<Probe> a;
    for (int i = 0; i < 10; i++)
        a.emplace_back(i);
    Probe *buf = a.begin();
    int moves_before = Probe::moves;
    Vector<Probe> b(std::move(a));
    CHECK(b.begin() == buf);
    CHECK_EQ(Probe::moves, moves_before); // no per-element work
    CHECK_EQ(a.size(), 0);
    CHECK(a.begin() == nullptr);
    Vector<Probe> c;
    c = std::move(b);
    CHECK(c.begin() == buf);
    CHECK_EQ(c.size(), 10);
}

TEST(move_only_elements)
{
    Vector<std::unique_ptr<int>> v;
    for (int i = 0; i < 50; i++)
        v.push_back(std::make_unique<int>(i));
    CHECK_EQ(v.size(), 50);
    if (v.size() == 50)
        CHECK_EQ(*v[49], 49);
}

TEST(reallocation_copies_when_move_may_throw)
{
    ThrowingMove::copies = 0;
    Vector<ThrowingMove> v;
    v.reserve(1);
    v.emplace_back(1);
    v.reserve(8);
    CHECK_EQ(ThrowingMove::copies, 1);
}

TEST(push_back_of_own_element)
{
    Vector<std::string> v;
    v.push_back(std::string(100, 'z')); // long enough to live on the heap
    for (int i = 0; i < 20; i++)
        v.push_back(v[0]); // aliasing: v[0] must survive reallocation
    CHECK_EQ(v.size(), 21);
    if (v.size() == 21)
        CHECK(v[20] == std::string(100, 'z'));
}

TEST(at_bounds_checks)
{
    Vector<int> v(3, 7);
    CHECK_EQ(v.size(), 3);
    bool threw = false;
    try {
        v.at(3);
    } catch (const std::out_of_range &) {
        threw = true;
    }
    CHECK(threw);
    CHECK_EQ(v.at(2), 7);
}

TEST(copy_that_throws_leaks_nothing)
{
    Bomb::alive = 0;
    Bomb::countdown = 1000;
    {
        Vector<Bomb> v;
        for (int i = 0; i < 10; i++)
            v.push_back(Bomb(i)); // copies (Bomb has no move ctor)
        Bomb::countdown = 5;       // 5th copy during the vector copy throws
        bool threw = false;
        try {
            Vector<Bomb> copy(v);
        } catch (const std::runtime_error &) {
            threw = true;
        }
        CHECK(threw);
        CHECK_EQ(Bomb::alive, 10); // partial copy fully destroyed
        CHECK_EQ(v.size(), 10);    // source untouched
        Bomb::countdown = 1000;
    }
    CHECK_EQ(Bomb::alive, 0);
}
