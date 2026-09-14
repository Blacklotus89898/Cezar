#include "traits.hpp"
#include "test.h"

#include <array>
#include <list>
#include <map>
#include <string>
#include <type_traits>
#include <vector>

// Template arguments contain commas, which split macro arguments: re-wrap them.
#define CHECK_T(...) CHECK((__VA_ARGS__))

namespace {
struct Money : tt::Comparable<Money> {
    long cents;
    explicit Money(long c) : cents(c) {}
    bool less(const Money &o) const { return cents < o.cents; }
};

struct NoSize {};
struct PrivateSize {
private:
    std::size_t size() const { return 0; }
};
struct HasSize {
    int size() const { return 3; }
};
} // namespace

TEST(is_same)
{
    CHECK_T(tt::is_same_v<int, int>);
    CHECK_T(!tt::is_same_v<int, long>);
    CHECK_T(!tt::is_same_v<int, const int>);
    CHECK_T(!tt::is_same_v<int, int &>);
    CHECK_T(tt::is_same<char, char>::value);
    CHECK_T(tt::is_same<char, char>{}); // integral_constant converts to bool
}

TEST(remove_const_volatile_cv)
{
    CHECK_T((std::is_same_v<tt::remove_const_t<const int>, int>));
    CHECK_T((std::is_same_v<tt::remove_const_t<int>, int>));
    CHECK_T((std::is_same_v<tt::remove_const_t<const int *>, const int *>)); // pointee const stays
    CHECK_T((std::is_same_v<tt::remove_const_t<int *const>, int *>));
    CHECK_T((std::is_same_v<tt::remove_cv_t<const volatile int>, int>));
    CHECK_T((std::is_same_v<tt::remove_cv_t<volatile long>, long>));
}

TEST(remove_reference_and_cvref)
{
    CHECK_T((std::is_same_v<tt::remove_reference_t<int &>, int>));
    CHECK_T((std::is_same_v<tt::remove_reference_t<int &&>, int>));
    CHECK_T((std::is_same_v<tt::remove_reference_t<const int &>, const int>));
    CHECK_T((std::is_same_v<tt::remove_cvref_t<const int &>, int>));
    CHECK_T((std::is_same_v<tt::remove_cvref_t<const std::string &&>, std::string>));
    CHECK_T((std::is_same_v<tt::remove_cvref_t<int>, int>));
}

TEST(is_pointer)
{
    CHECK_T(tt::is_pointer_v<int *>);
    CHECK_T(tt::is_pointer_v<const char *>);
    CHECK_T(tt::is_pointer_v<int **>);
    CHECK_T(tt::is_pointer_v<int *const>);
    CHECK_T(tt::is_pointer_v<int *volatile>);
    CHECK_T(!tt::is_pointer_v<int>);
    CHECK_T(!tt::is_pointer_v<int &>);
    CHECK_T(!tt::is_pointer_v<int[3]>);
}

TEST(conditional)
{
    CHECK_T((std::is_same_v<tt::conditional_t<true, int, double>, int>));
    CHECK_T((std::is_same_v<tt::conditional_t<false, int, double>, double>));
    CHECK_T((std::is_same_v<tt::conditional_t<sizeof(int) == 4, int, long>, int>));
}

namespace {
template <typename T, typename = void>
struct has_type : std::false_type {};
template <typename T>
struct has_type<T, std::void_t<typename T::type>> : std::true_type {};
} // namespace

TEST(enable_if)
{
    CHECK_T((std::is_same_v<tt::enable_if_t<true>, void>));
    CHECK_T((std::is_same_v<tt::enable_if_t<true, int>, int>));
    CHECK_T(has_type<tt::enable_if<true, int>>::value);
    CHECK_T(!has_type<tt::enable_if<false, int>>::value); // no `type` at all
}

TEST(array_size)
{
    char buf[64];
    int grid[3][5];
    (void)buf;
    (void)grid;
    CHECK_EQ(tt::array_size(buf), 64);
    CHECK_EQ(tt::array_size(grid), 3);
    constexpr int primes[] = {2, 3, 5, 7, 11};
    static constexpr std::size_t n = tt::array_size(primes); // usable at compile time
    CHECK_EQ(n, 5);
}

namespace {
template <typename T, typename = void>
struct array_size_accepts : std::false_type {};
template <typename T>
struct array_size_accepts<T, std::void_t<decltype(tt::array_size(std::declval<T &>()))>> : std::true_type {};
} // namespace

TEST(array_size_rejects_pointers)
{
    CHECK_T(array_size_accepts<int[4]>::value);
    CHECK_T(!array_size_accepts<int *>::value);
    CHECK_T(!array_size_accepts<std::vector<int>>::value);
}

TEST(has_size)
{
    CHECK_T(tt::has_size_v<std::vector<int>>);
    CHECK_T(tt::has_size_v<std::string>);
    CHECK_T(tt::has_size_v<HasSize>);
    CHECK_T(!tt::has_size_v<NoSize>);
    CHECK_T(!tt::has_size_v<PrivateSize>); // access checking is part of SFINAE
    CHECK_T(!tt::has_size_v<int>);
    CHECK_T(!tt::has_size_v<int[3]>);
}

TEST(is_iterable)
{
    CHECK_T(tt::is_iterable_v<std::vector<int>>);
    CHECK_T(tt::is_iterable_v<std::list<int>>);
    CHECK_T(tt::is_iterable_v<std::map<int, int>>);
    CHECK_T(tt::is_iterable_v<std::array<int, 2>>);
    CHECK_T(tt::is_iterable_v<int[4]>);
    CHECK_T(!tt::is_iterable_v<int>);
    CHECK_T(!tt::is_iterable_v<int *>);
    CHECK_T(!tt::is_iterable_v<HasSize>);
}

TEST(sfinae_overloads)
{
    std::vector<int> v{1, 2, 3, 4};
    CHECK_EQ(tt::size_or_minus_one(v), 4);
    CHECK_EQ(tt::size_or_minus_one(std::string("abc")), 3);
    CHECK_EQ(tt::size_or_minus_one(HasSize{}), 3);
    CHECK_EQ(tt::size_or_minus_one(42), -1);
    CHECK_EQ(tt::size_or_minus_one(NoSize{}), -1);
}

TEST(variadic_count_contains)
{
    CHECK_EQ(tt::count_v<>, 0);
    CHECK_EQ((tt::count_v<int, char, double>), 3);
    CHECK_T((tt::contains_v<int, char, int, double>));
    CHECK_T((!tt::contains_v<long, char, int, double>));
    CHECK_T((!tt::contains_v<int>));
    CHECK_T((!tt::contains_v<int, const int, int &>));
}

TEST(variadic_index_of)
{
    CHECK_EQ((tt::index_of_v<int, int, char, double>), 0);
    CHECK_EQ((tt::index_of_v<char, int, char, double>), 1);
    CHECK_EQ((tt::index_of_v<double, int, char, double>), 2);
    CHECK_EQ((tt::index_of_v<char, int, char, char>), 1); // first occurrence
}

TEST(fold_expressions)
{
    CHECK_EQ(tt::sum(), 0);
    CHECK_EQ(tt::sum(5), 5);
    CHECK_EQ(tt::sum(1, 2, 3, 4), 10);
    CHECK_T(tt::sum(1, 2.5, 3) == 6.5);
    static constexpr int compile_time = tt::sum(10, 20, 12);
    CHECK_EQ(compile_time, 42);

    CHECK_T(tt::all_true());
    CHECK_T(tt::all_true(true, 1, 'x'));
    CHECK_T(!tt::all_true(true, 0, true));
}

TEST(crtp_comparable)
{
    Money a(100), b(250), c(100);
    CHECK_T(a < b);
    CHECK_T(!(b < a));
    CHECK_T(b > a);
    CHECK_T(a <= c);
    CHECK_T(a >= c);
    CHECK_T(a == c);
    CHECK_T(a != b);
    CHECK_T(!(a != c));
    CHECK_T((std::is_empty_v<tt::Comparable<Money>>));     // no data, no vptr
    CHECK_T((!std::is_polymorphic_v<Money>));             // no virtual functions
    CHECK_EQ(sizeof(Money), sizeof(long));              // empty base optimisation
}
