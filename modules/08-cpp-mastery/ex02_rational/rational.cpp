#include "rational.hpp"

#include <numeric>
#include <ostream>
#include <stdexcept>

Rational::Rational(long long num, long long den) : num_(num), den_(den)
{
    // TODO: throw std::invalid_argument on den == 0; make den positive;
    //       divide both by std::gcd(num_, den_).
}

Rational &Rational::operator+=(const Rational &rhs)
{
    // TODO: a/b + c/d = (a*d + c*b) / (b*d), then normalise
    //       (constructing a Rational does that for you).
    (void)rhs;
    return *this;
}

Rational &Rational::operator-=(const Rational &rhs)
{
    // TODO: reuse += and unary minus.
    (void)rhs;
    return *this;
}

Rational &Rational::operator*=(const Rational &rhs)
{
    // TODO
    (void)rhs;
    return *this;
}

Rational &Rational::operator/=(const Rational &rhs)
{
    // TODO: throw std::domain_error if rhs is zero, BEFORE modifying *this.
    (void)rhs;
    return *this;
}

Rational Rational::operator-() const
{
    // TODO
    return *this;
}

Rational::operator double() const noexcept
{
    // TODO
    return 0.0;
}

// TODO: implement each in terms of the compound assignment. lhs is already a copy.
Rational operator+(Rational lhs, const Rational &rhs) { (void)rhs; return lhs; }
Rational operator-(Rational lhs, const Rational &rhs) { (void)rhs; return lhs; }
Rational operator*(Rational lhs, const Rational &rhs) { (void)rhs; return lhs; }
Rational operator/(Rational lhs, const Rational &rhs) { (void)rhs; return lhs; }

// TODO: == compares normalised members; < cross-multiplies. Build the other
//       four from those two.
bool operator==(const Rational &a, const Rational &b) noexcept { (void)a; (void)b; return false; }
bool operator!=(const Rational &a, const Rational &b) noexcept { (void)a; (void)b; return false; }
bool operator<(const Rational &a, const Rational &b) noexcept { (void)a; (void)b; return false; }
bool operator<=(const Rational &a, const Rational &b) noexcept { (void)a; (void)b; return false; }
bool operator>(const Rational &a, const Rational &b) noexcept { (void)a; (void)b; return false; }
bool operator>=(const Rational &a, const Rational &b) noexcept { (void)a; (void)b; return false; }

std::ostream &operator<<(std::ostream &os, const Rational &r)
{
    // TODO: "num/den", or "num" when den == 1. Return os so calls chain.
    (void)r;
    return os;
}
