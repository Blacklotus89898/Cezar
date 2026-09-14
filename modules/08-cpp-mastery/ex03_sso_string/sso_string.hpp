// ex03_sso_string — rule of five with a twist: the small-string optimisation.
//
// Lesson: docs/cpp/02-object-model.md (sections 1–3). Warm-up W2 in
// docs/lessons/02-cpp-core.md is the heap-only version: do it first.
//
// Most strings are short. Allocating 6 bytes for "eth0/1" costs a malloc, a
// free, a cache miss and ~16 bytes of allocator overhead. So libstdc++, libc++
// and MSVC all store short strings INSIDE the string object. This class does it
// the libstdc++ way:
//
//     data_  ──┐  points at local_ (small) or at a heap block (large)
//     size_    │  number of chars, not counting the terminating '\0'
//     cap_     │  chars that fit without reallocating (kLocalCap when small)
//     local_ <─┘  kLocalCap + 1 bytes of inline storage
//
// The invariant: data_[size_] == '\0' always, and data_ == local_ exactly when
// the string is small. is_small() is `data_ == local_`.
//
// THE classic bug (write it down, it's asked): a compiler-generated copy or move
// copies data_ as-is. For a small string, that makes the COPY point into the
// SOURCE's local_ buffer. It works until the source dies. So every special
// member must re-point data_ at its OWN local_ when the string is small. This
// is also why a moved-from small string still owns its bytes: the move had to
// copy them (a small "move" is a copy).
//
// Required behaviour:
//   - copy: deep. The copy is small iff it fits in kLocalCap.
//   - move of a LARGE string: steal the heap pointer (no allocation), and leave
//     the source empty and small.
//   - move of a SMALL string: copy the bytes; leave the source empty and small.
//   - moves and swap are noexcept.
//   - copy assignment gives the STRONG guarantee: if allocation throws, *this
//     is unchanged. Allocate first, then commit. Self-assignment is safe.
//   - growth (push_back, append, reserve) at least doubles the capacity, so
//     n push_backs cost amortised O(1) each.
//   - allocate with new char[], free with delete[]. The tests count new[] calls.
//
// Interview follow-ups: what's sizeof(std::string) on your platform (32 with
// libstdc++, 24 with libc++), and why did GCC's pre-C++11 copy-on-write string
// get banned by C++11 (operator[] may not invalidate, and COW needs atomics)?
#pragma once

#include <cstddef>
#include <string_view>

class SsoString {
public:
    static constexpr std::size_t kLocalCap = 15;

    SsoString() noexcept;
    SsoString(const char *s); // implicit on purpose, like std::string
    SsoString(const char *s, std::size_t n);

    SsoString(const SsoString &other);
    SsoString(SsoString &&other) noexcept;
    SsoString &operator=(const SsoString &other);
    SsoString &operator=(SsoString &&other) noexcept;
    ~SsoString();

    std::size_t size() const noexcept { return size_; }
    std::size_t capacity() const noexcept { return cap_; }
    bool empty() const noexcept { return size_ == 0; }
    bool is_small() const noexcept { return data_ == local_; }

    const char *c_str() const noexcept { return data_; }
    const char *data() const noexcept { return data_; }
    char &operator[](std::size_t i) noexcept { return data_[i]; }
    const char &operator[](std::size_t i) const noexcept { return data_[i]; }

    void reserve(std::size_t new_cap);                // never shrinks
    void push_back(char c);
    SsoString &append(const char *s, std::size_t n);  // s may point into *this
    SsoString &operator+=(std::string_view sv) { return append(sv.data(), sv.size()); }
    void clear() noexcept;                            // keeps capacity

    void swap(SsoString &other) noexcept;

    operator std::string_view() const noexcept { return {data_, size_}; }

private:
    // Replace the buffer with one holding at least new_cap chars (+1 for '\0'),
    // copying the current contents. Helper for reserve/push_back/append.
    void grow_to(std::size_t new_cap);

    char *data_;
    std::size_t size_;
    std::size_t cap_;
    char local_[kLocalCap + 1];
};

bool operator==(const SsoString &a, const SsoString &b) noexcept;
inline bool operator!=(const SsoString &a, const SsoString &b) noexcept { return !(a == b); }
