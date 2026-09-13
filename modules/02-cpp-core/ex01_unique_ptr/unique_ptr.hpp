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

    ~UniquePtr() { reset(); }

    UniquePtr(const UniquePtr &) = delete;
    UniquePtr &operator=(const UniquePtr &) = delete;

    UniquePtr(UniquePtr &&other) noexcept
        : ptr_(other.release()), del_(std::move(other.del_)) {}

    UniquePtr &operator=(UniquePtr &&other) noexcept
    {
        if (this != &other) {
            reset(other.release());
            del_ = std::move(other.del_);
        }
        return *this;
    }

    T *get() const noexcept { return ptr_; }
    T &operator*() const noexcept { return *ptr_; }
    T *operator->() const noexcept { return ptr_; }
    explicit operator bool() const noexcept { return ptr_ != nullptr; }

    T *release() noexcept
    {
        T *p = ptr_;
        ptr_ = nullptr;
        return p;
    }

    void reset(T *p = nullptr) noexcept
    {
        T *old = ptr_;
        ptr_ = p; // assign first: the deleter may observe *this
        if (old)
            del_(old);
    }

    void swap(UniquePtr &other) noexcept
    {
        std::swap(ptr_, other.ptr_);
        std::swap(del_, other.del_);
    }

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
    return UniquePtr<T>(new T(std::forward<Args>(args)...));
}
