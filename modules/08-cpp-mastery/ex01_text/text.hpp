// ex01_text — C++ fundamentals through string processing.
//
// Lesson: docs/cpp/01-foundations.md (sections 2, 5, 7, 8).
//
// Every function here is a classic interview warm-up, and each one exercises a
// fundamental you must be fluent in before anything "advanced" makes sense:
//
//   - Parameter passing. `std::string_view` for read-only text (no copy, no
//     allocation), `const std::vector<T>&` for read-only containers, `std::string`
//     BY VALUE for a "sink" parameter you're going to modify and return anyway,
//     and `std::string&` for in/out parameters.
//   - std::string_view is a (pointer, length) pair that does NOT own its bytes.
//     Returning a view into the caller's string is fine; returning a view into a
//     local std::string is a dangling pointer. trim() and split() return views
//     into their INPUT, so they're only valid while the input lives.
//   - std::optional<T> for "a value or nothing", instead of sentinel values
//     (-1, INT_MIN) or out-parameters plus a bool.
//   - <cctype> functions take an int that must be representable as unsigned char
//     (or EOF). Passing a plain `char` holding a byte >= 0x80 is undefined
//     behaviour on platforms where char is signed. Always cast:
//     std::isspace(static_cast<unsigned char>(c)).
//   - Signed overflow is undefined behaviour. parse_int must detect overflow
//     BEFORE it happens, not check the result afterwards.
//
// What to know cold for interviews:
//   - why string_view parameters beat `const std::string&` for text (literals,
//     substrings, char buffers all bind without allocating), and the dangling trap
//   - what `std::size_t` is, and why `for (size_t i = n - 1; i >= 0; --i)` never ends
//   - how to reverse the words of a string in place in O(n) time, O(1) extra space
#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace text {

// Remove leading and trailing ASCII whitespace (as classified by std::isspace).
// Returns a view into `s`.   trim("  a b \n") == "a b",  trim("   ") == "".
std::string_view trim(std::string_view s);

// Split on every occurrence of `delim`, keeping empty fields. Views into `s`.
//   split("a,b,,c", ',') == {"a", "b", "", "c"}
//   split("", ',')       == {""}          (one empty field, like Python)
//   split(",", ',')      == {"", ""}
std::vector<std::string_view> split(std::string_view s, char delim);

// Concatenate parts with `sep` between them. join({}, ",") == "".
// Compute the final size first and reserve() once.
std::string join(const std::vector<std::string> &parts, std::string_view sep);

// ASCII lower-case. Takes the string by value: the caller decides whether to
// copy (lvalue argument) or move (rvalue argument) into it.
std::string to_lower(std::string s);

// Parse a base-10 int: optional single leading '+' or '-', then one or more
// digits, nothing else (no whitespace). Returns std::nullopt on any syntax error
// or if the value doesn't fit in int. INT_MIN ("-2147483648") must parse.
std::optional<int> parse_int(std::string_view s);

// Number of maximal runs of non-whitespace characters.
std::size_t count_words(std::string_view s);

// Reverse the ORDER of the words, in place, collapsing runs of whitespace to a
// single ' ' and dropping leading/trailing whitespace.
//   "  the sky  is blue " -> "blue is sky the"
// Target: O(n) time, O(1) extra space (no second string, no vector of words).
void reverse_words(std::string &s);

// True if `s` reads the same forwards and backwards considering only
// alphanumeric characters, case-insensitively. "A man, a plan, a canal: Panama".
bool is_palindrome(std::string_view s);

} // namespace text
