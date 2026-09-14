#include "text.hpp"
#include "test.h"

#include <climits>
#include <string>
#include <utility>

using namespace text;

namespace {
bool same(const std::vector<std::string_view> &got, std::initializer_list<const char *> want)
{
    if (got.size() != want.size())
        return false;
    std::size_t i = 0;
    for (const char *w : want)
        if (got[i++] != w)
            return false;
    return true;
}
} // namespace

TEST(trim_basic)
{
    CHECK(trim("  a b \n") == "a b");
    CHECK(trim("abc") == "abc");
    CHECK(trim("\t\r\n x") == "x");
    CHECK(trim("x \v\f") == "x");
}

TEST(trim_empty_and_all_space)
{
    CHECK(trim("") == "");
    CHECK(trim("     ") == "");
    CHECK(trim("   ").empty());
}

TEST(trim_returns_view_into_input)
{
    std::string s = "  hello  ";
    std::string_view v = trim(s);
    CHECK(v == "hello");
    CHECK(v.data() == s.data() + 2); // no copy was made
}

TEST(trim_high_bytes_are_not_ub)
{
    // 0xA0 is a "negative char" where char is signed. Must not crash under UBSan
    // and must not be treated as whitespace in the "C" locale.
    std::string s = "\xA0x\xA0";
    CHECK_EQ(trim(s).size(), 3);
}

TEST(split_basic)
{
    CHECK(same(split("a,b,,c", ','), {"a", "b", "", "c"}));
    CHECK(same(split("abc", ','), {"abc"}));
    CHECK(same(split("", ','), {""}));
    CHECK(same(split(",", ','), {"", ""}));
    CHECK(same(split("a,", ','), {"a", ""}));
    CHECK(same(split(",a", ','), {"", "a"}));
}

TEST(split_views_point_into_input)
{
    std::string s = "ip:10.0.0.1:port";
    auto parts = split(s, ':');
    CHECK_EQ(parts.size(), 3);
    CHECK(parts[1] == "10.0.0.1");
    CHECK(parts[1].data() == s.data() + 3);
}

TEST(join_basic)
{
    CHECK(join({}, ",") == "");
    CHECK(join({"a"}, ",") == "a");
    CHECK(join({"a", "b", "c"}, ", ") == "a, b, c");
    CHECK(join({"", ""}, "-") == "-");
    CHECK(join({"x", "y"}, "") == "xy");
}

TEST(to_lower_copy_and_move)
{
    std::string s = "HeLLo 42!";
    std::string low = to_lower(s); // lvalue: copied, s untouched
    CHECK(low == "hello 42!");
    CHECK(s == "HeLLo 42!");
    CHECK(to_lower(std::string("ABC")) == "abc"); // rvalue: moved in
}

TEST(parse_int_valid)
{
    CHECK(parse_int("0") == 0);
    CHECK(parse_int("42") == 42);
    CHECK(parse_int("-17") == -17);
    CHECK(parse_int("+5") == 5);
    CHECK(parse_int("007") == 7);
    CHECK(parse_int("2147483647") == INT_MAX);
    CHECK(parse_int("-2147483648") == INT_MIN);
}

TEST(parse_int_invalid)
{
    CHECK(!parse_int(""));
    CHECK(!parse_int("-"));
    CHECK(!parse_int("+"));
    CHECK(!parse_int(" 1"));
    CHECK(!parse_int("1 "));
    CHECK(!parse_int("12a"));
    CHECK(!parse_int("--1"));
    CHECK(!parse_int("+-1"));
    CHECK(!parse_int("1.0"));
}

TEST(parse_int_overflow)
{
    CHECK(!parse_int("2147483648"));
    CHECK(!parse_int("-2147483649"));
    CHECK(!parse_int("99999999999"));
    CHECK(!parse_int("100000000000000000000000000000"));
}

TEST(count_words_basic)
{
    CHECK_EQ(count_words(""), 0);
    CHECK_EQ(count_words("   "), 0);
    CHECK_EQ(count_words("one"), 1);
    CHECK_EQ(count_words("  one two\tthree\n"), 3);
    CHECK_EQ(count_words("a  b"), 2);
}

TEST(reverse_words_basic)
{
    std::string s = "  the sky  is blue ";
    reverse_words(s);
    CHECK(s == "blue is sky the");

    std::string one = "word";
    reverse_words(one);
    CHECK(one == "word");

    std::string blank = "    ";
    reverse_words(blank);
    CHECK(blank == "");

    std::string two = "a b";
    reverse_words(two);
    CHECK(two == "b a");
}

TEST(is_palindrome_basic)
{
    CHECK(is_palindrome(""));
    CHECK(is_palindrome("a"));
    CHECK(is_palindrome("A man, a plan, a canal: Panama"));
    CHECK(is_palindrome(".,!"));
    CHECK(!is_palindrome("race a car"));
    CHECK(is_palindrome("No 'x' in Nixon"));
    CHECK(!is_palindrome("ab"));
}
