#include "rational.hpp"
#include "test.h"

#include <algorithm>
#include <sstream>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

namespace {
std::string str(const Rational &r)
{
    std::ostringstream os;
    os << r;
    return os.str();
}
} // namespace

TEST(type_properties)
{
    CHECK((std::is_nothrow_copy_constructible<Rational>::value));
    CHECK((std::is_convertible<int, Rational>::value));     // implicit from integers
    CHECK((!std::is_convertible<Rational, double>::value)); // explicit to double
    CHECK((std::is_constructible<double, Rational>::value));
}

TEST(default_is_zero)
{
    Rational r;
    CHECK_EQ(r.num(), 0);
    CHECK_EQ(r.den(), 1);
}

TEST(normalises_on_construction)
{
    Rational a(6, 8);
    CHECK_EQ(a.num(), 3);
    CHECK_EQ(a.den(), 4);

    Rational b(3, -9);
    CHECK_EQ(b.num(), -1);
    CHECK_EQ(b.den(), 3);

    Rational c(-4, -2);
    CHECK_EQ(c.num(), 2);
    CHECK_EQ(c.den(), 1);

    Rational z(0, -7);
    CHECK_EQ(z.num(), 0);
    CHECK_EQ(z.den(), 1);
}

TEST(zero_denominator_throws)
{
    bool threw = false;
    try {
        Rational r(1, 0);
        (void)r;
    } catch (const std::invalid_argument &) {
        threw = true;
    }
    CHECK(threw);
}

TEST(arithmetic)
{
    Rational half(1, 2), third(1, 3);
    CHECK(half + third == Rational(5, 6));
    CHECK(half - third == Rational(1, 6));
    CHECK(third - half == Rational(-1, 6));
    CHECK(half * third == Rational(1, 6));
    CHECK(half / third == Rational(3, 2));
    CHECK(-half == Rational(-1, 2));
    CHECK(Rational(2, 3) * Rational(3, 2) == 1);
    CHECK(Rational(1, 6) + Rational(1, 3) == Rational(1, 2)); // result normalised
}

TEST(compound_assignment_returns_reference)
{
    Rational r(1, 4);
    Rational &ref = (r += Rational(1, 4));
    CHECK(&ref == &r);
    CHECK(r == Rational(1, 2));
    (r *= 4) -= 1;
    CHECK(r == 1);
    r /= Rational(1, 3);
    CHECK(r == 3);
}

TEST(mixed_with_integers_both_sides)
{
    Rational r(1, 2);
    CHECK(r + 1 == Rational(3, 2));
    CHECK(1 + r == Rational(3, 2));
    CHECK(2 * r == 1);
    CHECK(1 / r == 2);
    CHECK(3 - r == Rational(5, 2));
}

TEST(division_by_zero_throws_and_keeps_value)
{
    Rational r(3, 4);
    bool threw = false;
    try {
        r /= Rational(0);
    } catch (const std::domain_error &) {
        threw = true;
    }
    CHECK(threw);
    CHECK(r == Rational(3, 4));
}

TEST(comparisons)
{
    Rational a(1, 3), b(1, 2), c(2, 6);
    CHECK(a < b);
    CHECK(!(b < a));
    CHECK(a == c);
    CHECK(a != b);
    CHECK(a <= c);
    CHECK(a >= c);
    CHECK(b > a);
    CHECK(Rational(-1, 2) < Rational(-1, 3));
    CHECK(Rational(-1, 2) < 0);

    std::vector<Rational> v{{3, 4}, {-1, 2}, {1, 8}, {5, 4}};
    std::sort(v.begin(), v.end());
    CHECK(v[0] == Rational(-1, 2));
    CHECK(v[3] == Rational(5, 4));
}

TEST(to_double)
{
    double d = static_cast<double>(Rational(3, 8));
    CHECK(d == 0.375);
}

TEST(stream_output)
{
    CHECK(str(Rational(3, 4)) == "3/4");
    CHECK(str(Rational(-6, 8)) == "-3/4");
    CHECK(str(Rational(10, 5)) == "2");
    CHECK(str(Rational()) == "0");

    std::ostringstream os;
    os << Rational(1, 2) << " and " << Rational(1, 3); // chaining
    CHECK(os.str() == "1/2 and 1/3");
}
