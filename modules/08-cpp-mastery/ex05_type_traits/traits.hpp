// ex05_type_traits — compile-time programming: traits, SFINAE, variadics, CRTP.
//
// Lesson: docs/cpp/04-templates.md (sections 4–9).
//
// <type_traits> isn't magic. Almost all of it is three techniques you can write
// yourself, and interviewers for library-heavy roles do ask you to:
//
//   1. PARTIAL SPECIALISATION as pattern matching on types.
//        template <class T> struct is_pointer        : false_type {};
//        template <class T> struct is_pointer<T *>   : true_type  {};
//      The compiler picks the MOST SPECIALISED template that matches.
//
//   2. SFINAE: "Substitution Failure Is Not An Error". If substituting a type
//      into a template's signature produces invalid code, that overload or
//      specialisation is silently discarded instead of being a compile error.
//      void_t<...> turns "this expression is valid" into a type you can match:
//        template <class T, class = void> struct has_size : false_type {};
//        template <class T>
//        struct has_size<T, void_t<decltype(std::declval<T&>().size())>> : true_type {};
//
//   3. VARIADIC TEMPLATES, recursion on packs, and C++17 FOLD EXPRESSIONS.
//        template <class... Ts> auto sum(Ts... xs) { return (xs + ... + 0); }
//
// Plus one design pattern: CRTP (Curiously Recurring Template Pattern). A base
// class template takes the derived class as a parameter, `struct Money :
// Comparable<Money>`, so the base can call derived members with ZERO virtual
// dispatch: static_cast<const Derived&>(*this).less(other).
//
// Rules for this file: don't use <type_traits> to implement these (the TESTS use
// it to check you). tt::true_type/false_type are provided.
//
// Every test here is really a compile-time fact. They're written as runtime
// CHECKs so a wrong stub fails a test instead of breaking the build. In real
// code you'd use static_assert.
#pragma once

#include <cstddef>
#include <utility> // std::declval only

namespace tt {

// ---- provided ---------------------------------------------------------------
template <typename T, T v>
struct integral_constant {
    static constexpr T value = v;
    using value_type = T;
    constexpr operator T() const noexcept { return value; }
};
using true_type = integral_constant<bool, true>;
using false_type = integral_constant<bool, false>;

// Every stub below compiles but gives a wrong answer. Replace each one.

// ---- 1. basic traits via partial specialisation -----------------------------

// TODO: add a partial specialisation is_same<T, T>.
template <typename T, typename U> struct is_same : false_type {};
template <typename T, typename U> inline constexpr bool is_same_v = is_same<T, U>::value;

// TODO: specialise for const T.
template <typename T> struct remove_const { using type = T; };
template <typename T> using remove_const_t = typename remove_const<T>::type;

// TODO: specialise for volatile T.
template <typename T> struct remove_volatile { using type = T; };

// TODO: compose remove_const and remove_volatile.
template <typename T> struct remove_cv { using type = T; };
template <typename T> using remove_cv_t = typename remove_cv<T>::type;

// TODO: specialise for T& and T&&.
template <typename T> struct remove_reference { using type = T; };
template <typename T> using remove_reference_t = typename remove_reference<T>::type;

// remove_cvref<const int&> is int. Order matters: strip the reference first.
template <typename T> struct remove_cvref { using type = T; }; // TODO
template <typename T> using remove_cvref_t = typename remove_cvref<T>::type;

// is_pointer must be true for `int *const` and `int *volatile` too.
// TODO: a helper matching T*, applied to remove_cv_t<T>.
template <typename T> struct is_pointer : false_type {};
template <typename T> inline constexpr bool is_pointer_v = is_pointer<T>::value;

// ---- 2. type-level if, enable_if --------------------------------------------

// TODO: specialise for B == false.
template <bool B, typename T, typename F> struct conditional { using type = T; };
template <bool B, typename T, typename F> using conditional_t = typename conditional<B, T, F>::type;

// enable_if<true, T>::type is T; enable_if<false, T> has NO member `type`.
// TODO: the primary template should be EMPTY; specialise for true.
template <bool B, typename T = void> struct enable_if { using type = T; };
template <bool B, typename T = void> using enable_if_t = typename enable_if<B, T>::type;

// ---- 3. arrays ----------------------------------------------------------------

// Number of elements of a built-in array, at compile time. array_size(buf) for
// `char buf[64]` is 64. Passing a pointer must NOT compile (that's the point:
// sizeof(p)/sizeof(*p) silently gives the wrong answer on a decayed pointer).
// TODO: take a reference to an array, T (&)[N], and deduce N.
template <typename T>
constexpr std::size_t array_size(const T &) noexcept
{
    return 0;
}

// ---- 4. detection idiom -------------------------------------------------------

template <typename...> using void_t = void;

// True if `t.size()` is a valid expression for an lvalue `T t`.
// TODO: primary `template <class T, class = void>` false, plus a specialisation
//       on void_t<decltype(std::declval<T&>().size())>.
template <typename T> struct has_size : false_type {};
template <typename T> inline constexpr bool has_size_v = has_size<T>::value;

// True if `begin(t)` and `end(t)` work in a range-for: either member begin()/end(),
// or T is a built-in array. (Free begin/end found by ADL: not required.)
// TODO
template <typename T> struct is_iterable : false_type {};
template <typename T> inline constexpr bool is_iterable_v = is_iterable<T>::value;

// Returns c.size() if the type has it, otherwise -1. Two overloads selected by
// SFINAE / enable_if on has_size_v (or tag dispatch, your choice).
// TODO
template <typename C>
long long size_or_minus_one(const C &)
{
    return -2;
}

// ---- 5. variadic templates ----------------------------------------------------

// Number of types in a pack. TODO: sizeof...
template <typename... Ts> inline constexpr std::size_t count_v = 99;

// True if T is one of Ts. TODO: recurse on the pack (or use a fold).
template <typename T, typename... Ts> struct contains : false_type {};
template <typename T, typename... Ts> inline constexpr bool contains_v = contains<T, Ts...>::value;

// Index of the FIRST T in Ts. Only needs to work when contains_v<T, Ts...>.
// (std::variant uses exactly this to map an alternative type to its index.)
// TODO: base case index_of<T, T, Ts...> is 0; otherwise 1 + index_of<T, Ts...>.
template <typename T, typename... Ts> struct index_of : integral_constant<std::size_t, 99> {};
template <typename T, typename... Ts> inline constexpr std::size_t index_of_v = index_of<T, Ts...>::value;

// sum() == 0, sum(1, 2.5, 3) == 6.5. Use a fold expression.
template <typename... Ts>
constexpr auto sum(Ts...)
{
    return -1; // TODO
}

// True if every argument is true. all_true() == true.
template <typename... Ts>
constexpr bool all_true(Ts...)
{
    return false; // TODO
}

// ---- 6. CRTP ------------------------------------------------------------------

// Derived provides `bool less(const Derived&) const`. Comparable gives it all six
// comparison operators, as hidden friends (found only by ADL). No virtuals.
template <typename Derived>
class Comparable {
    // TODO: const Derived &self() const { return static_cast<const Derived &>(*this); }
    //       and implement all six in terms of self().less(...).
    friend bool operator<(const Comparable &, const Comparable &) { return false; }
    friend bool operator>(const Comparable &, const Comparable &) { return false; }
    friend bool operator<=(const Comparable &, const Comparable &) { return false; }
    friend bool operator>=(const Comparable &, const Comparable &) { return false; }
    friend bool operator==(const Comparable &, const Comparable &) { return false; }
    friend bool operator!=(const Comparable &, const Comparable &) { return false; }
};

} // namespace tt
