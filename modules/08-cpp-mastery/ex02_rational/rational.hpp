// ex02_rational — designing a value type: invariants, constructors, operators.
//
// Lesson: docs/cpp/01-foundations.md (sections 10–12).
//
// A value type behaves like an int: copyable, comparable, printable, no identity.
// Designing one well is a surprisingly deep interview topic:
//
//   - CLASS INVARIANT. Every Rational is always stored normalised:
//       den > 0, and gcd(|num|, den) == 1, and zero is 0/1.
//     The constructor establishes it, every mutating operation re-establishes it,
//     and because the data is private nobody else can break it. That's what
//     encapsulation is FOR. Normalisation makes == a simple member compare.
//   - Constructor that can't establish the invariant (den == 0) must THROW:
//     there's no such thing as a half-built object in C++.
//   - IMPLICIT vs EXPLICIT. `Rational(long long num = 0, long long den = 1)` is
//     deliberately implicit, so `r + 1` and `1 + r` both work (the int converts).
//     `operator double()` is explicit, so a Rational never silently turns into a
//     lossy double in an expression.
//   - COMPOUND ASSIGNMENT AS MEMBERS, BINARY OPERATORS AS NON-MEMBERS. `+=`
//     modifies *this and returns *this by reference. `+` is a free function
//     built from `+=`, taking its left operand BY VALUE (it needs a copy anyway).
//     A member `operator+` would reject `1 + r`, because implicit conversions are
//     never applied to the object a member function is called on.
//   - Relational operators come from two primitives (== and <). Pre-C++20 you
//     write all six; C++20's `operator<=>` generates them (lesson 06).
//   - operator<< takes std::ostream& and returns it, so `os << a << b` chains.
//
// Overflow: ignore it for this exercise (tests stay small), but reduce by gcd
// early so intermediate products stay as small as reasonably possible.
#pragma once

#include <iosfwd>

class Rational {
public:
    // Throws std::invalid_argument if den == 0. Normalises (see invariant).
    Rational(long long num = 0, long long den = 1);

    long long num() const noexcept { return num_; }
    long long den() const noexcept { return den_; }

    Rational &operator+=(const Rational &rhs);
    Rational &operator-=(const Rational &rhs);
    Rational &operator*=(const Rational &rhs);
    Rational &operator/=(const Rational &rhs); // throws std::domain_error if rhs == 0

    Rational operator-() const; // unary minus

    explicit operator double() const noexcept;

private:
    long long num_;
    long long den_;
};

Rational operator+(Rational lhs, const Rational &rhs);
Rational operator-(Rational lhs, const Rational &rhs);
Rational operator*(Rational lhs, const Rational &rhs);
Rational operator/(Rational lhs, const Rational &rhs);

bool operator==(const Rational &a, const Rational &b) noexcept;
bool operator!=(const Rational &a, const Rational &b) noexcept;
bool operator<(const Rational &a, const Rational &b) noexcept;
bool operator<=(const Rational &a, const Rational &b) noexcept;
bool operator>(const Rational &a, const Rational &b) noexcept;
bool operator>=(const Rational &a, const Rational &b) noexcept;

// Prints "num/den", or just "num" when den == 1.   -3/4, 5, 0
std::ostream &operator<<(std::ostream &os, const Rational &r);
