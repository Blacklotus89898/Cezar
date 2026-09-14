#include "function.hpp"
#include "test.h"

#include <array>
#include <cstdlib>
#include <memory>
#include <new>
#include <string>
#include <type_traits>
#include <vector>

// ---- count scalar heap allocations -------------------------------------------
static long g_news = 0;
void *operator new(std::size_t n)
{
    ++g_news;
    if (void *p = std::malloc(n ? n : 1))
        return p;
    throw std::bad_alloc();
}
// Out of line so gcc 11 doesn't pair an inlined free() with `new` and warn (-Wmismatched-new-delete).
[[gnu::noinline]] static void release(void *p) noexcept { std::free(p); }
void operator delete(void *p) noexcept { release(p); }
void operator delete(void *p, std::size_t) noexcept { release(p); }

namespace {

int add(int a, int b) { return a + b; }

struct Tracked {
    static int alive, copies;
    int id;
    explicit Tracked(int i) : id(i) { ++alive; }
    Tracked(const Tracked &o) : id(o.id) { ++alive; ++copies; }
    Tracked(Tracked &&o) noexcept : id(o.id) { ++alive; }
    ~Tracked() { --alive; }
};
int Tracked::alive = 0, Tracked::copies = 0;

// Callable whose move constructor may throw: must go to the heap.
struct ThrowingMove {
    ThrowingMove() = default;
    ThrowingMove(const ThrowingMove &) = default;
    ThrowingMove(ThrowingMove &&) noexcept(false) {}
    int operator()() const { return 7; }
};

} // namespace

TEST(type_properties)
{
    using F = Function<int(int)>;
    CHECK((std::is_nothrow_move_constructible_v<F>));
    CHECK((std::is_nothrow_move_assignable_v<F>));
    CHECK((std::is_copy_constructible_v<F>));
    CHECK((std::is_constructible_v<F, int (*)(int)>));
    CHECK((!std::is_constructible_v<F, int>));               // not callable
    CHECK((!std::is_constructible_v<F, std::string (*)()>)); // wrong signature
    CHECK((std::is_constructible_v<Function<long(int)>, int (*)(int)>)); // R convertible
    CHECK(sizeof(F) <= 4 * sizeof(void *) + alignof(std::max_align_t));
}

TEST(empty_throws)
{
    Function<void()> f;
    CHECK(!f);
    bool threw = false;
    try {
        f();
    } catch (const std::bad_function_call &) {
        threw = true;
    }
    CHECK(threw);
    Function<void()> g(nullptr);
    CHECK(!g);
}

TEST(function_pointer_and_lambda)
{
    Function<int(int, int)> f(add);
    CHECK(f);
    CHECK_EQ(f(2, 3), 5);
    f = [](int a, int b) { return a * b; };
    CHECK_EQ(f(2, 3), 6);
    int base = 100;
    f = [base](int a, int b) { return base + a - b; };
    CHECK_EQ(f(5, 1), 104);
}

TEST(small_callable_is_inline_no_allocation)
{
    int x = 1, y = 2;
    long before = g_news;
    Function<int()> f([&x, &y] { return x + y; });
    CHECK_EQ(g_news - before, 0);
    CHECK(f.is_inline());
    CHECK_EQ(f(), 3);
    Function<int()> g(std::move(f));
    CHECK_EQ(g_news - before, 0);
    CHECK_EQ(g(), 3);
}

TEST(large_callable_goes_to_heap)
{
    std::array<long, 16> big{};
    big[15] = 42;
    long before = g_news;
    Function<long()> f([big] { return big[15]; });
    CHECK_EQ(g_news - before, 1);
    CHECK(!f.is_inline());
    CHECK_EQ(f(), 42);

    Function<long()> g(std::move(f)); // move steals the pointer: no allocation
    CHECK_EQ(g_news - before, 1);
    CHECK(!f);
    CHECK_EQ(g(), 42);

    Function<long()> h(g); // copy allocates a new heap object
    CHECK_EQ(g_news - before, 2);
    CHECK_EQ(h(), 42);
}

TEST(throwing_move_goes_to_heap)
{
    Function<int()> f(ThrowingMove{});
    CHECK(!f.is_inline());
    CHECK_EQ(f(), 7);
}

TEST(move_leaves_source_empty)
{
    Function<int()> a([] { return 1; });
    Function<int()> b(std::move(a));
    CHECK(!a);
    CHECK(b);
    Function<int()> c;
    c = std::move(b);
    CHECK(!b);
    CHECK_EQ(c(), 1);
}

TEST(copies_have_independent_state)
{
    Function<int()> counter([n = 0]() mutable { return ++n; });
    CHECK_EQ(counter(), 1);
    CHECK_EQ(counter(), 2);
    Function<int()> copy = counter;
    CHECK_EQ(copy(), 3);
    CHECK_EQ(copy(), 4);
    CHECK_EQ(counter(), 3); // original unaffected by the copy's calls
}

TEST(destroys_callable_exactly_once)
{
    Tracked::alive = 0;
    {
        Tracked t(1);
        Function<int()> small([t] { return t.id; });
        std::array<char, 64> pad{};
        Function<int()> large([t, pad] { return t.id + pad[0]; });
        CHECK_EQ(Tracked::alive, 3);
        Function<int()> s2(small), l2(large);
        CHECK_EQ(Tracked::alive, 5);
        Function<int()> s3(std::move(s2)), l3(std::move(l2));
        CHECK_EQ(Tracked::alive, 5);
        s3 = large; // destroys s3's Tracked, copies large's
        CHECK_EQ(Tracked::alive, 5);
        l3 = nullptr;
        CHECK_EQ(Tracked::alive, 4);
    }
    CHECK_EQ(Tracked::alive, 0);
}

TEST(copy_assign_and_self_assign)
{
    Function<std::string()> a([] { return std::string("a"); });
    Function<std::string()> b([] { return std::string("b"); });
    a = b;
    CHECK(a() == "b");
    Function<std::string()> &ra = a;
    a = ra;
    CHECK(a() == "b");
    a = std::move(ra);
    CHECK(a && a() == "b");
}

TEST(reference_arguments_and_forwarding)
{
    Function<void(int &)> inc([](int &x) { ++x; });
    int v = 1;
    inc(v);
    CHECK_EQ(v, 2);

    Tracked::copies = 0;
    Function<int(Tracked &&)> sink([](Tracked &&t) { Tracked mine(std::move(t)); return mine.id; });
    CHECK_EQ(sink(Tracked(9)), 9);
    Function<int(const Tracked &)> peek([](const Tracked &t) { return t.id; });
    Tracked t(5);
    CHECK_EQ(peek(t), 5);
    CHECK_EQ(Tracked::copies, 0); // arguments are forwarded, never copied
}

TEST(move_only_argument)
{
    Function<int(std::unique_ptr<int>)> take([](std::unique_ptr<int> p) { return *p; });
    CHECK_EQ(take(std::make_unique<int>(11)), 11);
}

TEST(stored_in_vector)
{
    std::vector<Function<int(int)>> pipeline;
    pipeline.emplace_back([](int x) { return x + 1; });
    pipeline.emplace_back([](int x) { return x * 10; });
    std::array<int, 32> table{};
    table[3] = 1000;
    pipeline.emplace_back([table](int x) { return x + table[3]; });
    pipeline.emplace_back(+[](int x) { return -x; }); // unary + decays a captureless lambda to a function pointer
    int x = 2;
    for (auto &stage : pipeline)
        x = stage(x);
    CHECK_EQ(x, -1030);
}

TEST(void_return_discards)
{
    int hits = 0;
    Function<void(int)> f([&hits](int n) { hits += n; return 123; }); // result ignored
    f(4);
    CHECK_EQ(hits, 4);
}
