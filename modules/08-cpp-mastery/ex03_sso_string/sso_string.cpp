#include "sso_string.hpp"

#include <algorithm>
#include <cstring>
#include <utility>

SsoString::SsoString() noexcept : data_(local_), size_(0), cap_(kLocalCap)
{
    local_[0] = '\0';
}

SsoString::SsoString(const char *s) : SsoString(s, std::strlen(s)) {}

SsoString::SsoString(const char *s, std::size_t n) : SsoString()
{
    if (n > kLocalCap) {
        data_ = new char[n + 1];
        cap_ = n;
    }
    std::memcpy(data_, s, n);
    data_[n] = '\0';
    size_ = n;
}

SsoString::SsoString(const SsoString &other) : SsoString(other.data_, other.size_) {}

SsoString::SsoString(SsoString &&other) noexcept : SsoString()
{
    if (other.is_small()) {
        std::memcpy(local_, other.local_, other.size_ + 1);
        size_ = other.size_;
    } else {
        data_ = other.data_;
        size_ = other.size_;
        cap_ = other.cap_;
        other.data_ = other.local_;
        other.cap_ = kLocalCap;
    }
    other.size_ = 0;
    other.local_[0] = '\0';
}

SsoString &SsoString::operator=(const SsoString &other)
{
    if (this != &other) {
        SsoString tmp(other); // may throw: *this untouched
        swap(tmp);
    }
    return *this;
}

SsoString &SsoString::operator=(SsoString &&other) noexcept
{
    if (this != &other) {
        SsoString tmp(std::move(other));
        swap(tmp);
    }
    return *this;
}

SsoString::~SsoString()
{
    if (!is_small())
        delete[] data_;
}

void SsoString::grow_to(std::size_t new_cap)
{
    char *p = new char[new_cap + 1];
    std::memcpy(p, data_, size_ + 1);
    if (!is_small())
        delete[] data_;
    data_ = p;
    cap_ = new_cap;
}

void SsoString::reserve(std::size_t new_cap)
{
    if (new_cap > cap_)
        grow_to(new_cap);
}

void SsoString::push_back(char c)
{
    if (size_ == cap_)
        grow_to(cap_ * 2);
    data_[size_++] = c;
    data_[size_] = '\0';
}

SsoString &SsoString::append(const char *s, std::size_t n)
{
    if (size_ + n > cap_) {
        // s may alias our own buffer, which grow_to frees: copy the new bytes
        // into the new block BEFORE the old one goes away.
        std::size_t new_cap = std::max(size_ + n, cap_ * 2);
        char *p = new char[new_cap + 1];
        std::memcpy(p, data_, size_);
        std::memcpy(p + size_, s, n);
        if (!is_small())
            delete[] data_;
        data_ = p;
        cap_ = new_cap;
    } else {
        std::memmove(data_ + size_, s, n);
    }
    size_ += n;
    data_[size_] = '\0';
    return *this;
}

void SsoString::clear() noexcept
{
    size_ = 0;
    data_[0] = '\0';
}

void SsoString::swap(SsoString &other) noexcept
{
    if (this == &other)
        return;
    // Pointer swapping is only valid for heap buffers; small contents must be
    // copied between the two local_ arrays. Go through a temporary buffer.
    char tmp_local[kLocalCap + 1];
    bool this_small = is_small(), other_small = other.is_small();

    if (this_small)
        std::memcpy(tmp_local, local_, size_ + 1);
    char *this_heap = this_small ? nullptr : data_;

    if (other_small) {
        std::memcpy(local_, other.local_, other.size_ + 1);
        data_ = local_;
    } else {
        data_ = other.data_;
    }

    if (this_small) {
        std::memcpy(other.local_, tmp_local, size_ + 1);
        other.data_ = other.local_;
    } else {
        other.data_ = this_heap;
    }

    std::swap(size_, other.size_);
    std::swap(cap_, other.cap_);
}

bool operator==(const SsoString &a, const SsoString &b) noexcept
{
    return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size()) == 0;
}
