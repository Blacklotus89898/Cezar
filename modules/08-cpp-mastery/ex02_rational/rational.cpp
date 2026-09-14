#include "rational.hpp"

#include <numeric>
#include <ostream>
#include <stdexcept>

Rational::Rational(long long num, long long den) : num_(num), den_(den)
{
    if (den_ == 0)
        throw std::invalid_argument("Rational: zero denominator");
    if (den_ < 0) {
        num_ = -num_;
        den_ = -den_;
    }
    long long g = std::gcd(num_, den_); // std::gcd works on absolute values; gcd(0, d) == d
    num_ /= g;
    den_ /= g;
}

Rational &Rational::operator+=(const Rational &rhs)
{
    long long g = std::gcd(den_, rhs.den_);
    *this = Rational(num_ * (rhs.den_ / g) + rhs.num_ * (den_ / g), den_ / g * rhs.den_);
    return *this;
}

Rational &Rational::operator-=(const Rational &rhs)
{
    return *this += -rhs;
}

Rational &Rational::operator*=(const Rational &rhs)
{
    // Cross-reduce first: (a/b)*(c/d) with gcd(a,d) and gcd(c,b) divided out.
    long long g1 = std::gcd(num_, rhs.den_);
    long long g2 = std::gcd(rhs.num_, den_);
    if (g1 == 0) g1 = 1;
    if (g2 == 0) g2 = 1;
    *this = Rational((num_ / g1) * (rhs.num_ / g2), (den_ / g2) * (rhs.den_ / g1));
    return *this;
}

Rational &Rational::operator/=(const Rational &rhs)
{
    if (rhs.num_ == 0)
        throw std::domain_error("Rational: division by zero");
    return *this *= Rational(rhs.den_, rhs.num_);
}

Rational Rational::operator-() const
{
    Rational r = *this; // already normalised; negating keeps it normalised
    r.num_ = -r.num_;
    return r;
}

Rational::operator double() const noexcept
{
    return static_cast<double>(num_) / static_cast<double>(den_);
}

Rational operator+(Rational lhs, const Rational &rhs) { return lhs += rhs; }
Rational operator-(Rational lhs, const Rational &rhs) { return lhs -= rhs; }
Rational operator*(Rational lhs, const Rational &rhs) { return lhs *= rhs; }
Rational operator/(Rational lhs, const Rational &rhs) { return lhs /= rhs; }

bool operator==(const Rational &a, const Rational &b) noexcept
{
    return a.num() == b.num() && a.den() == b.den();
}
bool operator!=(const Rational &a, const Rational &b) noexcept { return !(a == b); }
bool operator<(const Rational &a, const Rational &b) noexcept
{
    return a.num() * b.den() < b.num() * a.den(); // dens are positive: no sign flip
}
bool operator<=(const Rational &a, const Rational &b) noexcept { return !(b < a); }
bool operator>(const Rational &a, const Rational &b) noexcept { return b < a; }
bool operator>=(const Rational &a, const Rational &b) noexcept { return !(a < b); }

std::ostream &operator<<(std::ostream &os, const Rational &r)
{
    os << r.num();
    if (r.den() != 1)
        os << '/' << r.den();
    return os;
}
