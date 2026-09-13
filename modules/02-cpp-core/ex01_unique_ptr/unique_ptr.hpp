// ex01_unique_ptr — RAII and move semantics, from scratch.
//
// RAII: a resource's lifetime is bound to an object's lifetime. The destructor
// releases it, so every exit path (return, exception, break) is leak-free.
//
// Move semantics: UniquePtr is MOVE-ONLY. Copying would mean two owners → double
// delete. Moving transfers ownership and leaves the source empty (nullptr).
//
// What to know cold for interviews:
//   - rule of 0 / 3 / 5, and why `= delete` the copy operations here
//   - why the move operations should be noexcept (std::vector only moves
//     elements on reallocation if the move ctor is noexcept)
//   - self-move-assignment must not destroy the object (`p = std::move(p)`)
//   - reset() must be safe even if the deleter re-enters and touches this pointer:
//     swap the new pointer in FIRST, then delete the old one
#pragma once

#include <cstddef>
#include <utility>

template <typename T>
struct DefaultDelete {
    void operator()(T *p) const noexcept { delete p; }
};

template <typename T, typename Deleter = DefaultDelete<T>>
class UniquePtr {
public:
    UniquePtr() noexcept = default;
    explicit UniquePtr(T *p) noexcept : ptr_(p) {}
    UniquePtr(T *p, Deleter d) noexcept : ptr_(p), del_(std::move(d)) {}

    // TODO: destructor, deleted copy ctor/assign, noexcept move ctor/assign,
    //       get, operator*, operator->, explicit operator bool, release, reset, swap.
    ~UniquePtr() {}
    T *get() const noexcept { return nullptr; }
    T &operator*() const noexcept { return *ptr_; }
    T *operator->() const noexcept { return ptr_; }
    explicit operator bool() const noexcept { return false; }
    T *release() noexcept { return nullptr; }
    void reset(T *p = nullptr) noexcept { (void)p; }
    void swap(UniquePtr &other) noexcept { (void)other; }

    Deleter &get_deleter() noexcept { return del_; }

private:
    T *ptr_ = nullptr;
    Deleter del_{};
};

// Perfect forwarding: pass constructor arguments through with their value
// category preserved (lvalues stay lvalues, rvalues stay rvalues).
template <typename T, typename... Args>
UniquePtr<T> make_unique_ptr(Args &&...args)
{
    return UniquePtr<T>(); // TODO: new T(std::forward<Args>(args)...)
}
