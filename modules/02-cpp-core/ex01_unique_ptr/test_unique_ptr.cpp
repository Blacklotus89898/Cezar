#include "unique_ptr.hpp"
#include "test.h"

#include <cstdio>
#include <string>
#include <type_traits>
#include <vector>

namespace {

struct Tracked {
    static int alive;
    int value;
    explicit Tracked(int v) : value(v) { ++alive; }
    ~Tracked() { --alive; }
};
int Tracked::alive = 0;

struct CountingDeleter {
    int *calls;
    void operator()(Tracked *p) const
    {
        ++*calls;
        delete p;
    }
};

} // namespace

TEST(type_properties)
{
    // These are compile-time facts; if they're wrong the class is wrong.
    CHECK((!std::is_copy_constructible<UniquePtr<int>>::value));
    CHECK((!std::is_copy_assignable<UniquePtr<int>>::value));
    CHECK((std::is_nothrow_move_constructible<UniquePtr<int>>::value));
    CHECK((std::is_nothrow_move_assignable<UniquePtr<int>>::value));
    CHECK((!std::is_convertible<int *, UniquePtr<int>>::value)); // explicit ctor
}

TEST(destructor_releases)
{
    Tracked::alive = 0;
    {
        UniquePtr<Tracked> p(new Tracked(5));
        CHECK(static_cast<bool>(p));
        CHECK_EQ(p->value, 5);
        CHECK_EQ((*p).value, 5);
        CHECK_EQ(Tracked::alive, 1);
    }
    CHECK_EQ(Tracked::alive, 0);
}

TEST(move_transfers_ownership)
{
    Tracked::alive = 0;
    {
        UniquePtr<Tracked> a(new Tracked(1));
        Tracked *raw = a.get();
        UniquePtr<Tracked> b(std::move(a));
        CHECK(a.get() == nullptr);
        CHECK(b.get() == raw);
        UniquePtr<Tracked> c(new Tracked(2));
        c = std::move(b); // must delete the Tracked(2) c used to own
        CHECK_EQ(Tracked::alive, 1);
        CHECK(c.get() == raw);
        CHECK(!b);
    }
    CHECK_EQ(Tracked::alive, 0);
}

TEST(self_move_assignment_is_safe)
{
    Tracked::alive = 0;
    UniquePtr<Tracked> a(new Tracked(3));
    UniquePtr<Tracked> &alias = a;
    a = std::move(alias);
    CHECK(a.get() != nullptr);
    CHECK_EQ(a->value, 3);
    a.reset();
    CHECK_EQ(Tracked::alive, 0);
}

TEST(release_and_reset)
{
    Tracked::alive = 0;
    UniquePtr<Tracked> p(new Tracked(9));
    Tracked *raw = p.release();
    CHECK(!p);
    CHECK_EQ(Tracked::alive, 1);
    p.reset(raw);
    p.reset(new Tracked(10));
    CHECK_EQ(Tracked::alive, 1);
    CHECK_EQ(p->value, 10);
    p.reset();
    CHECK_EQ(Tracked::alive, 0);
}

TEST(custom_deleter)
{
    Tracked::alive = 0;
    int calls = 0;
    {
        UniquePtr<Tracked, CountingDeleter> p(new Tracked(1), CountingDeleter{&calls});
        UniquePtr<Tracked, CountingDeleter> q(std::move(p));
        CHECK_EQ(calls, 0);
    }
    CHECK_EQ(calls, 1); // exactly once, by q
    CHECK_EQ(Tracked::alive, 0);
}

TEST(make_unique_ptr_forwards)
{
    auto s = make_unique_ptr<std::string>(3, 'x');
    CHECK(s.get() != nullptr);
    if (s)
        CHECK_STREQ(s->c_str(), "xxx");
}

TEST(works_inside_std_vector)
{
    Tracked::alive = 0;
    {
        std::vector<UniquePtr<Tracked>> v;
        for (int i = 0; i < 100; i++)
            v.push_back(UniquePtr<Tracked>(new Tracked(i))); // forces reallocation + moves
        CHECK_EQ(Tracked::alive, 100);
        CHECK(v[42].get() != nullptr);
        if (v[42])
            CHECK_EQ(v[42]->value, 42);
    }
    CHECK_EQ(Tracked::alive, 0);
}
