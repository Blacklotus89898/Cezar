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

    // TODO: construct(v) / construct(std::move(v)).
    Optional(const T &v) : engaged_(false) { (void)v; }
    Optional(T &&v) noexcept(std::is_nothrow_move_constructible_v<T>) : engaged_(false) { (void)v; }

    // TODO: construct from *other if other is engaged.
    Optional(const Optional &other) : engaged_(false) { (void)other; }

    // TODO: construct from std::move(*other). Other stays engaged (moved-from T).
    Optional(Optional &&other) noexcept(std::is_nothrow_move_constructible_v<T>) : engaged_(false)
    {
        (void)other;
    }

    ~Optional() { reset(); }

    Optional &operator=(std::nullopt_t) noexcept
    {
        reset();
        return *this;
    }

    // TODO: the four cases (see the table above).
    Optional &operator=(const Optional &other)
    {
        (void)other;
        return *this;
    }

    Optional &operator=(Optional &&other) noexcept(std::is_nothrow_move_constructible_v<T> &&
                                                  std::is_nothrow_move_assignable_v<T>)
    {
        (void)other;
        return *this;
    }

    // Destroys any current value, then constructs a new T in place from args.
    template <typename... Args>
    T &emplace(Args &&...args)
    {
        // TODO: reset(), then construct(std::forward<Args>(args)...).
        ((void)args, ...);
        return **this;
    }

    void reset() noexcept
    {
        // TODO: if engaged, call the destructor explicitly and clear the flag.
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
    // TODO: the check.
    T &value() & { return *ptr(); }
    const T &value() const & { return *ptr(); }

    template <typename U>
    T value_or(U &&fallback) const &
    {
        // TODO: engaged ? *ptr() : static_cast<T>(std::forward<U>(fallback))
        return static_cast<T>(std::forward<U>(fallback));
    }

    void swap(Optional &other) noexcept(std::is_nothrow_move_constructible_v<T> &&
                                        std::is_nothrow_swappable_v<T>)
    {
        // TODO: both engaged -> swap values; one engaged -> move it across and
        //       reset the source; neither -> nothing.
        (void)other;
    }

private:
    template <typename... Args>
    void construct(Args &&...args)
    {
        // TODO: placement new into storage_, THEN set engaged_.
        ((void)args, ...);
    }

    T *ptr() noexcept { return static_cast<T *>(static_cast<void *>(storage_)); }
    const T *ptr() const noexcept { return static_cast<const T *>(static_cast<const void *>(storage_)); }

    alignas(T) unsigned char storage_[sizeof(T)];
    bool engaged_;
};

template <typename T>
bool operator==(const Optional<T> &a, const Optional<T> &b)
{
    // TODO: equal if both empty, or both engaged with equal values.
    (void)a;
    (void)b;
    return false;
}

template <typename T>
bool operator!=(const Optional<T> &a, const Optional<T> &b)
{
    return !(a == b);
}
