#include "optional.hpp"
#include "test.h"

#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>
#include <type_traits>

namespace {

// Counts live objects and every special member call.
struct Probe {
    static int alive, ctor, copy_ctor, move_ctor, copy_assign, move_assign, dtor;
    static void zero() { alive = ctor = copy_ctor = move_ctor = copy_assign = move_assign = dtor = 0; }

    int v;
    explicit Probe(int x = 0) : v(x) { ++alive; ++ctor; }
    Probe(const Probe &o) : v(o.v) { ++alive; ++copy_ctor; }
    Probe(Probe &&o) noexcept : v(o.v) { o.v = -1; ++alive; ++move_ctor; }
    Probe &operator=(const Probe &o) { v = o.v; ++copy_assign; return *this; }
    Probe &operator=(Probe &&o) noexcept { v = o.v; o.v = -1; ++move_assign; return *this; }
    ~Probe() { --alive; ++dtor; }
    bool operator==(const Probe &o) const { return v == o.v; }
};
int Probe::alive, Probe::ctor, Probe::copy_ctor, Probe::move_ctor, Probe::copy_assign, Probe::move_assign, Probe::dtor;

struct NoDefault {
    explicit NoDefault(int x) : v(x) {}
    int v;
};

struct ThrowOnCopy {
    static int alive;
    ThrowOnCopy() { ++alive; }
    ThrowOnCopy(const ThrowOnCopy &) { throw std::runtime_error("copy"); }
    ~ThrowOnCopy() { --alive; }
};
int ThrowOnCopy::alive = 0;

struct Aligned {
    alignas(32) std::uint8_t x;
};

} // namespace

TEST(default_constructs_no_value)
{
    Probe::zero();
    {
        Optional<Probe> o;
        CHECK(!o.has_value());
        CHECK(!o);
        CHECK_EQ(Probe::ctor, 0);
        Optional<Probe> n(std::nullopt);
        CHECK(!n);
    }
    CHECK_EQ(Probe::dtor, 0); // nothing constructed, nothing destroyed
    Optional<NoDefault> nd;   // must compile: T needn't be default constructible
    CHECK(!nd);
}

TEST(storage_is_inline_and_aligned)
{
    CHECK(sizeof(Optional<int>) <= 2 * sizeof(int));
    CHECK(alignof(Optional<double>) >= alignof(double));
    CHECK(alignof(Optional<Aligned>) >= 32);
    Optional<Aligned> a(Aligned{7});
    CHECK_EQ(reinterpret_cast<std::uintptr_t>(&*a) % 32, 0);
}

TEST(construct_from_value)
{
    Probe::zero();
    {
        Probe p(5);
        Optional<Probe> a(p);
        CHECK(a.has_value());
        CHECK_EQ(a->v, 5);
        CHECK_EQ(Probe::copy_ctor, 1);

        Optional<Probe> b(Probe(6));
        CHECK_EQ((*b).v, 6);
        CHECK_EQ(Probe::move_ctor, 1);
        CHECK_EQ(Probe::alive, 3);
    }
    CHECK_EQ(Probe::alive, 0);
}

TEST(emplace_constructs_in_place)
{
    Probe::zero();
    Optional<Probe> o;
    Probe &ref = o.emplace(42);
    CHECK_EQ(ref.v, 42);
    CHECK(&ref == &*o);
    CHECK_EQ(Probe::ctor, 1);
    CHECK_EQ(Probe::copy_ctor + Probe::move_ctor, 0);

    o.emplace(43); // destroys the old value first
    CHECK_EQ(Probe::dtor, 1);
    CHECK_EQ(Probe::alive, 1);
    CHECK_EQ(o->v, 43);

    Optional<std::string> s;
    s.emplace(3, 'x');
    CHECK(*s == "xxx");
}

TEST(reset_destroys)
{
    Probe::zero();
    Optional<Probe> o(Probe(1));
    CHECK_EQ(Probe::alive, 1);
    o.reset();
    CHECK(!o);
    CHECK_EQ(Probe::alive, 0);
    o.reset(); // idempotent
    CHECK_EQ(Probe::dtor, 2); // temporary + the reset one
    o = std::nullopt;
    CHECK_EQ(Probe::alive, 0);
}

TEST(copy_and_move_construct)
{
    Probe::zero();
    {
        Optional<Probe> a(Probe(9));
        Optional<Probe> b(a);
        CHECK(b && b->v == 9);
        CHECK(a && a->v == 9);

        Optional<Probe> c(std::move(a));
        CHECK(c && c->v == 9);
        CHECK(a.has_value());   // still engaged...
        CHECK_EQ(a->v, -1);     // ...holding a moved-from Probe

        Optional<Probe> empty;
        Optional<Probe> d(empty);
        Optional<Probe> e(std::move(empty));
        CHECK(!d && !e);
    }
    CHECK_EQ(Probe::alive, 0);
}

TEST(copy_assign_four_cases)
{
    Probe::zero();
    {
        Optional<Probe> empty, full(Probe(1)), other(Probe(2));
        Probe::zero();
        Probe::alive = 2;

        Optional<Probe> e1;
        e1 = empty; // empty <- empty
        CHECK(!e1);
        CHECK_EQ(Probe::ctor + Probe::copy_ctor + Probe::copy_assign + Probe::dtor, 0);

        e1 = full; // empty <- engaged: copy construct
        CHECK(e1 && e1->v == 1);
        CHECK_EQ(Probe::copy_ctor, 1);

        e1 = other; // engaged <- engaged: copy ASSIGN, no destroy/construct
        CHECK_EQ(e1->v, 2);
        CHECK_EQ(Probe::copy_assign, 1);
        CHECK_EQ(Probe::copy_ctor, 1);
        CHECK_EQ(Probe::dtor, 0);

        e1 = empty; // engaged <- empty: destroy
        CHECK(!e1);
        CHECK_EQ(Probe::dtor, 1);
        CHECK_EQ(Probe::alive, 2);

        full = full; // self-assignment
        CHECK(full && full->v == 1);
    }
    CHECK_EQ(Probe::alive, 0);
}

TEST(move_assign_four_cases)
{
    Probe::zero();
    {
        Optional<Probe> a, b(Probe(1)), c(Probe(2)), empty;
        Probe::zero();
        Probe::alive = 2;

        a = std::move(b); // empty <- engaged: move construct
        CHECK(a && a->v == 1);
        CHECK_EQ(Probe::move_ctor, 1);

        a = std::move(c); // engaged <- engaged: move assign
        CHECK_EQ(a->v, 2);
        CHECK_EQ(Probe::move_assign, 1);
        CHECK_EQ(Probe::dtor, 0);

        a = std::move(empty); // engaged <- empty: destroy
        CHECK(!a);
        CHECK_EQ(Probe::dtor, 1);
    }
    CHECK_EQ(Probe::alive, 0);
}

TEST(value_checked_access)
{
    Optional<int> o;
    bool threw = false;
    try {
        (void)o.value();
    } catch (const std::bad_optional_access &) {
        threw = true;
    }
    CHECK(threw);
    o = Optional<int>(3);
    CHECK_EQ(o.value(), 3);
    o.value() = 4;
    CHECK_EQ(*o, 4);
    const Optional<int> &co = o;
    CHECK_EQ(co.value(), 4);
}

TEST(value_or)
{
    Optional<std::string> name;
    CHECK(name.value_or("unknown") == "unknown");
    name = Optional<std::string>(std::string("eth0"));
    CHECK(name.value_or("unknown") == "eth0");
    Optional<int> n;
    CHECK_EQ(n.value_or(7), 7);
}

TEST(move_only_type)
{
    Optional<std::unique_ptr<int>> a(std::make_unique<int>(5));
    Optional<std::unique_ptr<int>> b(std::move(a));
    CHECK(b && **b == 5);
    CHECK(a && *a == nullptr);
    Optional<std::unique_ptr<int>> c;
    c = std::move(b);
    CHECK_EQ(**c, 5);
    std::unique_ptr<int> out = *std::move(c); // rvalue operator*
    CHECK_EQ(*out, 5);
}

TEST(exception_during_construct_leaves_empty)
{
    ThrowOnCopy::alive = 0;
    {
        ThrowOnCopy src;
        Optional<ThrowOnCopy> o;
        bool threw = false;
        try {
            o.emplace(src);
        } catch (const std::runtime_error &) {
            threw = true;
        }
        CHECK(threw);
        CHECK(!o.has_value()); // destructor must not run on a never-constructed T
    }
    CHECK_EQ(ThrowOnCopy::alive, 0);
}

TEST(swap_cases)
{
    Probe::zero();
    {
        Optional<Probe> a(Probe(1)), b(Probe(2)), e;
        a.swap(b);
        CHECK(a->v == 2 && b->v == 1);
        a.swap(e);
        CHECK(!a && e->v == 2);
        a.swap(e);
        CHECK(a->v == 2 && !e);
        Optional<Probe> e2;
        e.swap(e2);
        CHECK(!e && !e2);
    }
    CHECK_EQ(Probe::alive, 0);
}

TEST(equality)
{
    Optional<int> a(1), b(1), c(2), e1, e2;
    CHECK(a == b);
    CHECK(a != c);
    CHECK(e1 == e2);
    CHECK(a != e1);
    CHECK(e1 != a);
}

TEST(noexcept_propagates)
{
    CHECK((std::is_nothrow_move_constructible_v<Optional<int>>));
    CHECK((std::is_nothrow_move_constructible_v<Optional<std::string>>));
    CHECK((std::is_nothrow_default_constructible_v<Optional<NoDefault>>));
}
