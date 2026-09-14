#include "sso_string.hpp"

#include <algorithm>
#include <cstring>
#include <utility>

// The stub below only handles strings that fit in local_, and gets several
// special members wrong in exactly the ways the header warns about.

SsoString::SsoString() noexcept : data_(local_), size_(0), cap_(kLocalCap)
{
    local_[0] = '\0';
}

SsoString::SsoString(const char *s) : SsoString(s, std::strlen(s)) {}

SsoString::SsoString(const char *s, std::size_t n) : SsoString()
{
    // TODO: if n > kLocalCap, allocate new char[n + 1] and set cap_.
    n = std::min(n, kLocalCap);
    std::memcpy(data_, s, n);
    data_[n] = '\0';
    size_ = n;
}

SsoString::SsoString(const SsoString &other) : SsoString()
{
    // TODO: deep copy (delegating to the (const char*, size_t) constructor is easiest).
    (void)other;
}

SsoString::SsoString(SsoString &&other) noexcept : SsoString()
{
    // TODO: small -> copy bytes into OUR local_; large -> steal pointer.
    //       Leave other empty and small either way.
    (void)other;
}

SsoString &SsoString::operator=(const SsoString &other)
{
    // TODO: strong guarantee: build a copy first (may throw), then swap.
    (void)other;
    return *this;
}

SsoString &SsoString::operator=(SsoString &&other) noexcept
{
    // TODO: self-move must be harmless.
    (void)other;
    return *this;
}

SsoString::~SsoString()
{
    // TODO: free the heap buffer if there is one.
}

void SsoString::grow_to(std::size_t new_cap)
{
    // TODO: new char[new_cap + 1], copy size_ + 1 bytes, free old heap block, update cap_.
    (void)new_cap;
}

void SsoString::reserve(std::size_t new_cap)
{
    // TODO
    (void)new_cap;
}

void SsoString::push_back(char c)
{
    // TODO: grow (doubling) when full; keep the '\0' terminator.
    (void)c;
}

SsoString &SsoString::append(const char *s, std::size_t n)
{
    // TODO: s may point INTO this string's buffer. If you reallocate, copy the
    //       appended bytes before freeing the old block. Use memmove otherwise.
    (void)s;
    (void)n;
    return *this;
}

void SsoString::clear() noexcept
{
    // TODO
}

void SsoString::swap(SsoString &other) noexcept
{
    // TODO: std::swap on the members is WRONG for small strings (data_ would point
    //       into the other object). Handle small/large on each side.
    (void)other;
}

bool operator==(const SsoString &a, const SsoString &b) noexcept
{
    // TODO: sizes equal and memcmp (not strcmp: embedded '\0' is allowed).
    (void)a;
    (void)b;
    return false;
}
