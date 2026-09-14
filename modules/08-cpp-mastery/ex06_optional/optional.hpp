// ex06_optional — manual object lifetime: aligned storage, placement new,
// explicit destructor calls, and the four-way assignment matrix.
//
// Lesson: docs/cpp/04-templates.md (section 10) and docs/lessons/02-cpp-core.md §8.
//
// std::optional<T> holds a T *inside itself* (no heap), or nothing. So it must
// separate "memory for a T" from "a T object living in that memory":
//
//     alignas(T) unsigned char storage_[sizeof(T)];   raw bytes, correctly aligned
//     bool engaged_;                                   is there a live T in there?
//
//   construct:  ::new (static_cast<void *>(storage_)) T(args...);   placement new
//   access:     *static_cast<T *>(static_cast<void *>(storage_))
//   destroy:    ptr()->~T();                                        explicit dtor call
//
// A default-constructed Optional<T> must NOT construct a T. That's why the
// storage is unsigned char[], not a T member: T might have no default
// constructor, or an expensive one, or side effects.
//
// Assignment has four cases, and interviewers love asking you to enumerate them:
//
//     this \ other   | empty                  | engaged
//     ---------------+------------------------+------------------------------------
//     empty          | nothing                | construct T from other's value
//     engaged        | destroy our T          | ASSIGN T from other's value (T::operator=)
//
// In the engaged/engaged case use T's assignment, not destroy + construct: it's
// cheaper, and if construction threw half-way we'd be left with no value.
//
// Exception safety: if constructing the T throws, engaged_ must still be false.
// Set it only AFTER placement new returns.
//
// Beyond the tests (mention it in an interview): the real std::optional<int>
// is trivially copyable and trivially destructible, which needs conditionally
// defined special members (layers of base classes pre-C++20, `requires`
// clauses on the special members in C++20). Also std::launder, for the
// language-lawyer corner of placement new.
#pragma once

#include <new>
#include <optional> // only for std::nullopt_t / std::nullopt / std::bad_optional_access
#include <type_traits>
#include <utility>

template <typename T>
class Optional {
public:
    using value_type = T;

    Optional() noexcept : engaged_(false) {}
    Optional(std::nullopt_t) noexcept : engaged_(false) {}

    Optional(const T &v) : engaged_(false) { construct(v); }
    Optional(T &&v) noexcept(std::is_nothrow_move_constructible_v<T>) : engaged_(false)
    {
        construct(std::move(v));
    }

    Optional(const Optional &other) : engaged_(false)
    {
        if (other.engaged_)
            construct(*other);
    }

    Optional(Optional &&other) noexcept(std::is_nothrow_move_constructible_v<T>) : engaged_(false)
    {
        if (other.engaged_)
            construct(std::move(*other)); // other stays engaged, holding a moved-from T
    }

    ~Optional() { reset(); }

    Optional &operator=(std::nullopt_t) noexcept
    {
        reset();
        return *this;
    }

    Optional &operator=(const Optional &other)
    {
        if (engaged_ && other.engaged_)
            **this = *other;
        else if (other.engaged_)
            construct(*other);
        else
            reset();
        return *this;
    }

    Optional &operator=(Optional &&other) noexcept(std::is_nothrow_move_constructible_v<T> &&
                                                  std::is_nothrow_move_assignable_v<T>)
    {
        if (engaged_ && other.engaged_)
            **this = std::move(*other);
        else if (other.engaged_)
            construct(std::move(*other));
        else
            reset();
        return *this;
    }

    // Destroys any current value, then constructs a new T in place from args.
    template <typename... Args>
    T &emplace(Args &&...args)
    {
        reset();
        construct(std::forward<Args>(args)...);
        return **this;
    }

    void reset() noexcept
    {
        if (engaged_) {
            ptr()->~T();
            engaged_ = false;
        }
    }

    bool has_value() const noexcept { return engaged_; }
    explicit operator bool() const noexcept { return engaged_; }

    // Unchecked access (UB if empty, like std::optional).
    T &operator*() & noexcept { return *ptr(); }
    const T &operator*() const & noexcept { return *ptr(); }
    T &&operator*() && noexcept { return std::move(*ptr()); }
    T *operator->() noexcept { return ptr(); }
    const T *operator->() const noexcept { return ptr(); }

    // Checked access: throws std::bad_optional_access if empty.
    T &value() &
    {
        if (!engaged_)
            throw std::bad_optional_access();
        return *ptr();
    }
    const T &value() const &
    {
        if (!engaged_)
            throw std::bad_optional_access();
        return *ptr();
    }

    template <typename U>
    T value_or(U &&fallback) const &
    {
        return engaged_ ? *ptr() : static_cast<T>(std::forward<U>(fallback));
    }

    void swap(Optional &other) noexcept(std::is_nothrow_move_constructible_v<T> &&
                                        std::is_nothrow_swappable_v<T>)
    {
        if (engaged_ && other.engaged_) {
            using std::swap;
            swap(**this, *other);
        } else if (engaged_) {
            other.construct(std::move(**this));
            reset();
        } else if (other.engaged_) {
            construct(std::move(*other));
            other.reset();
        }
    }

private:
    template <typename... Args>
    void construct(Args &&...args)
    {
        ::new (static_cast<void *>(storage_)) T(std::forward<Args>(args)...);
        engaged_ = true; // only after the constructor succeeded
    }

    T *ptr() noexcept { return static_cast<T *>(static_cast<void *>(storage_)); }
    const T *ptr() const noexcept { return static_cast<const T *>(static_cast<const void *>(storage_)); }

    alignas(T) unsigned char storage_[sizeof(T)];
    bool engaged_;
};

template <typename T>
bool operator==(const Optional<T> &a, const Optional<T> &b)
{
    if (a.has_value() != b.has_value())
        return false;
    return !a.has_value() || *a == *b;
}

template <typename T>
bool operator!=(const Optional<T> &a, const Optional<T> &b)
{
    return !(a == b);
}
