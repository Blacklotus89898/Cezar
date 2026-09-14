#include "text.hpp"

#include <algorithm>
#include <cctype>
#include <climits>

namespace text {

namespace {
bool is_space(char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; }
} // namespace

std::string_view trim(std::string_view s)
{
    std::size_t b = 0, e = s.size();
    while (b < e && is_space(s[b]))
        ++b;
    while (e > b && is_space(s[e - 1]))
        --e;
    return s.substr(b, e - b);
}

std::vector<std::string_view> split(std::string_view s, char delim)
{
    std::vector<std::string_view> out;
    std::size_t start = 0;
    for (;;) {
        std::size_t pos = s.find(delim, start);
        if (pos == std::string_view::npos) {
            out.push_back(s.substr(start));
            return out;
        }
        out.push_back(s.substr(start, pos - start));
        start = pos + 1;
    }
}

std::string join(const std::vector<std::string> &parts, std::string_view sep)
{
    if (parts.empty())
        return {};
    std::size_t total = sep.size() * (parts.size() - 1);
    for (const auto &p : parts)
        total += p.size();

    std::string out;
    out.reserve(total);
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (i)
            out += sep;
        out += parts[i];
    }
    return out;
}

std::string to_lower(std::string s)
{
    for (char &c : s)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::optional<int> parse_int(std::string_view s)
{
    std::size_t i = 0;
    bool neg = false;
    if (i < s.size() && (s[i] == '+' || s[i] == '-')) {
        neg = s[i] == '-';
        ++i;
    }
    if (i == s.size())
        return std::nullopt;

    // Accumulate as a NEGATIVE number: the negative range is one larger, so
    // INT_MIN is representable without special-casing.
    int value = 0;
    for (; i < s.size(); ++i) {
        char c = s[i];
        if (c < '0' || c > '9')
            return std::nullopt;
        int d = c - '0';
        if (value < (INT_MIN + d) / 10)
            return std::nullopt;
        value = value * 10 - d;
    }
    if (!neg) {
        if (value == INT_MIN)
            return std::nullopt;
        value = -value;
    }
    return value;
}

std::size_t count_words(std::string_view s)
{
    std::size_t n = 0;
    bool in_word = false;
    for (char c : s) {
        if (is_space(c)) {
            in_word = false;
        } else if (!in_word) {
            in_word = true;
            ++n;
        }
    }
    return n;
}

void reverse_words(std::string &s)
{
    // 1. Compact: copy words left, single space between them.
    std::size_t w = 0;
    for (std::size_t r = 0; r < s.size();) {
        if (is_space(s[r])) {
            ++r;
            continue;
        }
        if (w)
            s[w++] = ' ';
        while (r < s.size() && !is_space(s[r]))
            s[w++] = s[r++];
    }
    s.resize(w);

    // 2. Reverse everything, then reverse each word back.
    std::reverse(s.begin(), s.end());
    for (auto b = s.begin(); b != s.end();) {
        auto e = std::find(b, s.end(), ' ');
        std::reverse(b, e);
        b = (e == s.end()) ? e : e + 1;
    }
}

bool is_palindrome(std::string_view s)
{
    if (s.empty())
        return true;
    std::size_t i = 0, j = s.size() - 1;
    auto alnum = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0; };
    auto lower = [](char c) { return std::tolower(static_cast<unsigned char>(c)); };
    while (i < j) {
        if (!alnum(s[i])) {
            ++i;
        } else if (!alnum(s[j])) {
            --j;
        } else {
            if (lower(s[i]) != lower(s[j]))
                return false;
            ++i;
            --j;
        }
    }
    return true;
}

} // namespace text
