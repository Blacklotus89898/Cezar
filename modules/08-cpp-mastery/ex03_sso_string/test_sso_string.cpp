#include "sso_string.hpp"
#include "test.h"

#include <cstdlib>
#include <new>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

// ---- Count array allocations (the class must use new[] / delete[]) ----------
static long g_new_arrays = 0;
static long g_delete_arrays = 0;
static bool g_fail_next_new = false;

void *operator new[](std::size_t n)
{
    if (g_fail_next_new) {
        g_fail_next_new = false;
        throw std::bad_alloc();
    }
    ++g_new_arrays;
    if (void *p = std::malloc(n ? n : 1))
        return p;
    throw std::bad_alloc();
}
void operator delete[](void *p) noexcept
{
    if (p)
        ++g_delete_arrays;
    std::free(p);
}
void operator delete[](void *p, std::size_t) noexcept { operator delete[](p); }

namespace {
const char *kLong = "this string is definitely longer than fifteen chars";

bool inside(const SsoString &s)
{
    const char *obj = static_cast<const char *>(static_cast<const void *>(&s));
    return s.data() >= obj && s.data() < obj + sizeof(SsoString);
}
} // namespace

TEST(type_properties)
{
    CHECK((std::is_nothrow_move_constructible<SsoString>::value));
    CHECK((std::is_nothrow_move_assignable<SsoString>::value));
    CHECK((std::is_nothrow_default_constructible<SsoString>::value));
    CHECK((std::is_copy_constructible<SsoString>::value));
}

TEST(default_is_empty_small)
{
    SsoString s;
    CHECK_EQ(s.size(), 0);
    CHECK(s.empty());
    CHECK(s.is_small());
    CHECK_EQ(s.capacity(), SsoString::kLocalCap);
    CHECK_STREQ(s.c_str(), "");
}

TEST(short_string_does_not_allocate)
{
    long before = g_new_arrays;
    SsoString s("eth0/1");
    CHECK_EQ(g_new_arrays - before, 0);
    CHECK(s.is_small());
    CHECK(inside(s));
    CHECK_STREQ(s.c_str(), "eth0/1");
    CHECK_EQ(s.size(), 6);

    SsoString fifteen("123456789012345"); // exactly kLocalCap
    CHECK(fifteen.is_small());
    CHECK_EQ(g_new_arrays - before, 0);
}

TEST(long_string_allocates_once)
{
    long before = g_new_arrays;
    {
        SsoString s(kLong);
        CHECK_EQ(g_new_arrays - before, 1);
        CHECK(!s.is_small());
        CHECK(!inside(s));
        CHECK_STREQ(s.c_str(), kLong);
        CHECK(s.capacity() >= s.size());

        SsoString sixteen("1234567890123456");
        CHECK(!sixteen.is_small());
    }
    CHECK_EQ(g_new_arrays, g_delete_arrays);
}

TEST(copy_small_points_at_own_buffer)
{
    SsoString *a = new SsoString("short");
    SsoString b(*a);
    CHECK(b.is_small());
    CHECK(inside(b)); // the classic bug: b.data_ == a->local_
    delete a;         // if b pointed into *a, the next line reads freed memory
    CHECK_STREQ(b.c_str(), "short");
}

TEST(copy_long_is_deep)
{
    SsoString a(kLong);
    SsoString b(a);
    CHECK(a.data() != b.data());
    b[0] = 'T';
    CHECK_EQ(a[0], 't');
    CHECK_STREQ(b.c_str() + 1, kLong + 1);
}

TEST(move_long_steals_pointer)
{
    SsoString a(kLong);
    const char *buf = a.data();
    long before = g_new_arrays;
    SsoString b(std::move(a));
    CHECK_EQ(g_new_arrays - before, 0);
    CHECK(b.data() == buf);
    CHECK_STREQ(b.c_str(), kLong);
    CHECK(a.empty());
    CHECK(a.is_small());
    CHECK_STREQ(a.c_str(), "");
}

TEST(move_small_copies_bytes)
{
    SsoString a("tiny");
    SsoString b(std::move(a));
    CHECK(b.is_small());
    CHECK(inside(b));
    CHECK_STREQ(b.c_str(), "tiny");
    CHECK(a.empty());
    CHECK_STREQ(a.c_str(), "");
}

TEST(copy_assign_all_combinations)
{
    SsoString s1("aa"), s2("bb"), l1(kLong), l2("another string that is quite long");
    s1 = s2;
    CHECK(s1 == s2);
    CHECK(inside(s1));
    s1 = l1;
    CHECK(s1 == l1);
    CHECK(s1.data() != l1.data());
    l2 = s2;
    CHECK(l2 == s2);
    l1 = l2;
    CHECK_STREQ(l1.c_str(), "bb");
}

TEST(move_assign_all_combinations)
{
    SsoString a("small"), b(kLong), c("x"), d("yet another long string, still over 15");
    const char *bbuf = b.data();
    a = std::move(b); // small <- large
    CHECK(a.data() == bbuf);
    CHECK(b.empty());
    c = std::move(a); // small <- large (again)
    CHECK(c.data() == bbuf);
    d = std::move(c); // large <- large: d's old buffer must be freed (ASan checks)
    CHECK(d.data() == bbuf);
    SsoString e("e");
    d = std::move(e); // large <- small
    CHECK_STREQ(d.c_str(), "e");
    CHECK(inside(d));
}

TEST(self_assignment)
{
    SsoString a("small"), b(kLong);
    SsoString &ra = a, &rb = b;
    a = ra;
    b = rb;
    CHECK_STREQ(a.c_str(), "small");
    CHECK_STREQ(b.c_str(), kLong);
    a = std::move(ra);
    b = std::move(rb);
    CHECK_STREQ(a.c_str(), "small");
    CHECK_STREQ(b.c_str(), kLong);
}

TEST(copy_assign_strong_guarantee)
{
    SsoString target("keep me");
    SsoString source(kLong);
    g_fail_next_new = true;
    bool threw = false;
    try {
        target = source;
    } catch (const std::bad_alloc &) {
        threw = true;
    }
    g_fail_next_new = false;
    CHECK(threw);
    CHECK_STREQ(target.c_str(), "keep me");
    CHECK_EQ(target.size(), 7);
}

TEST(push_back_crosses_boundary)
{
    SsoString s;
    std::string ref;
    for (int i = 0; i < 100; ++i) {
        char c = static_cast<char>('a' + i % 26);
        s.push_back(c);
        ref.push_back(c);
        CHECK_EQ(s.size(), ref.size());
        CHECK_STREQ(s.c_str(), ref.c_str());
        CHECK_EQ(s.is_small(), ref.size() <= SsoString::kLocalCap);
    }
}

TEST(push_back_amortised_growth)
{
    long before = g_new_arrays;
    SsoString s;
    for (int i = 0; i < 10000; ++i)
        s.push_back('x');
    CHECK(g_new_arrays - before <= 14); // doubling from 15: ~10 allocations
    CHECK_EQ(s.size(), 10000);
}

TEST(append_and_plus_equals)
{
    SsoString s("eth");
    s += "0/";
    s += "1";
    CHECK_STREQ(s.c_str(), "eth0/1");
    s += " is the uplink interface";
    CHECK_STREQ(s.c_str(), "eth0/1 is the uplink interface");
    CHECK(!s.is_small());
    s.append("", 0);
    CHECK_EQ(s.size(), 30);
}

TEST(append_from_self)
{
    SsoString s("abcdefgh"); // 8 chars, small; doubling needs the heap
    s.append(s.data(), s.size());
    CHECK_STREQ(s.c_str(), "abcdefghabcdefgh");
    s.append(s.data(), s.size());
    CHECK_STREQ(s.c_str(), "abcdefghabcdefghabcdefghabcdefgh");
    SsoString t("xy");
    t.append(t.data(), 2); // stays small, overlapping-safe
    CHECK_STREQ(t.c_str(), "xyxy");
}

TEST(reserve_and_clear)
{
    SsoString s("abc");
    s.reserve(100);
    CHECK(s.capacity() >= 100);
    CHECK_STREQ(s.c_str(), "abc");
    const char *buf = s.data();
    s.reserve(10); // never shrinks
    CHECK(s.data() == buf);
    long before = g_new_arrays;
    for (int i = 0; i < 97; ++i)
        s.push_back('z');
    CHECK_EQ(g_new_arrays - before, 0);
    std::size_t cap = s.capacity();
    s.clear();
    CHECK(s.empty());
    CHECK_STREQ(s.c_str(), "");
    CHECK_EQ(s.capacity(), cap);
}

TEST(swap_all_combinations)
{
    SsoString a("small-a"), b("small-b");
    a.swap(b);
    CHECK_STREQ(a.c_str(), "small-b");
    CHECK_STREQ(b.c_str(), "small-a");
    CHECK(inside(a) && inside(b));

    SsoString l(kLong);
    const char *lbuf = l.data();
    a.swap(l);
    CHECK(a.data() == lbuf);
    CHECK_STREQ(l.c_str(), "small-b");
    CHECK(inside(l));

    l.swap(a);
    CHECK(l.data() == lbuf);
    CHECK_STREQ(a.c_str(), "small-b");
    CHECK(inside(a));
}

TEST(no_leaks_in_vector)
{
    long news = g_new_arrays, dels = g_delete_arrays;
    {
        std::vector<SsoString> v;
        for (int i = 0; i < 50; ++i)
            v.emplace_back(i % 2 ? "s" : kLong);
        std::vector<SsoString> w = v;
        v.erase(v.begin(), v.begin() + 10);
        CHECK_STREQ(w[1].c_str(), "s");
        CHECK_STREQ(v[0].c_str(), kLong);
    }
    CHECK_EQ(g_new_arrays - news, g_delete_arrays - dels);
}

TEST(equality_and_string_view)
{
    SsoString a("abc"), b("abc"), c("abd");
    CHECK(a == b);
    CHECK(a != c);
    std::string_view sv = a;
    CHECK(sv == "abc");
    CHECK(SsoString("ab\0c", 4).size() == 4); // embedded NUL
}
