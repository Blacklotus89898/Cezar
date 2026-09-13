// ex02_vector — the C++ object model: raw storage vs. constructed objects.
//
// `new T[n]` default-constructs n objects. A vector must NOT do that: capacity
// is raw bytes, only [0, size) holds live objects. So we separate:
//
//   allocate raw memory      ::operator new(n * sizeof(T))
//   construct in place       ::new (static_cast<void*>(p)) T(args...)   (placement new)
//   destroy in place         p->~T()
//   free raw memory          ::operator delete(p)
//
// Rule of five: destructor, copy ctor, copy assign, move ctor, move assign.
// Copy-and-swap gives a strongly exception-safe copy assignment for free.
//
// Growth: multiply capacity (x2) so push_back is amortised O(1).
// On reallocation MOVE elements if T's move ctor is noexcept, otherwise COPY
// (std::move_if_noexcept) — that is what keeps the strong exception guarantee.
#pragma once

#include <cstddef>
#include <new>
#include <stdexcept>
#include <utility>

template <typename T>
class Vector {
public:
    Vector() noexcept = default;

    // TRAP: if a constructor body throws, the destructor does NOT run (the object
    // never finished constructing) — the elements built so far would leak.
    // Delegating to Vector() first makes the object "constructed" before the body
    // runs, so a throw below DOES invoke ~Vector and cleans up.
    explicit Vector(std::size_t n, const T &value = T()) : Vector()
    {
        reserve(n);
        for (std::size_t i = 0; i < n; i++)
            push_back(value);
    }

    ~Vector()
    {
        clear();
        ::operator delete(data_);
    }

    Vector(const Vector &other) : Vector()
    {
        reserve(other.size_);
        for (std::size_t i = 0; i < other.size_; i++)
            push_back(other.data_[i]);
    }

    Vector(Vector &&other) noexcept
        : data_(std::exchange(other.data_, nullptr)),
          size_(std::exchange(other.size_, 0)),
          cap_(std::exchange(other.cap_, 0)) {}

    // Unified assignment: `other` is copy- or move-constructed by the caller,
    // then we swap. Handles self-assignment and gives the strong guarantee.
    Vector &operator=(Vector other) noexcept
    {
        swap(other);
        return *this;
    }

    void swap(Vector &other) noexcept
    {
        std::swap(data_, other.data_);
        std::swap(size_, other.size_);
        std::swap(cap_, other.cap_);
    }

    void reserve(std::size_t new_cap)
    {
        if (new_cap <= cap_)
            return;
        T *fresh = static_cast<T *>(::operator new(new_cap * sizeof(T)));
        std::size_t built = 0;
        try {
            for (; built < size_; built++)
                ::new (static_cast<void *>(fresh + built)) T(std::move_if_noexcept(data_[built]));
        } catch (...) {
            for (std::size_t i = 0; i < built; i++)
                fresh[i].~T();
            ::operator delete(fresh);
            throw; // old buffer untouched: strong guarantee
        }
        for (std::size_t i = 0; i < size_; i++)
            data_[i].~T();
        ::operator delete(data_);
        data_ = fresh;
        cap_ = new_cap;
    }

    template <typename... Args>
    T &emplace_back(Args &&...args)
    {
        if (size_ == cap_) {
            // Construct into a temporary first: args might alias an element
            // of *this (v.push_back(v[0])) that reallocation would invalidate.
            T tmp(std::forward<Args>(args)...);
            reserve(cap_ ? cap_ * 2 : 1);
            ::new (static_cast<void *>(data_ + size_)) T(std::move(tmp));
        } else {
            ::new (static_cast<void *>(data_ + size_)) T(std::forward<Args>(args)...);
        }
        return data_[size_++];
    }

    void push_back(const T &v) { emplace_back(v); }
    void push_back(T &&v) { emplace_back(std::move(v)); }

    void pop_back()
    {
        data_[--size_].~T();
    }

    void clear() noexcept
    {
        while (size_ > 0)
            data_[--size_].~T(); // destroy in reverse order of construction
    }

    T &at(std::size_t i)
    {
        if (i >= size_)
            throw std::out_of_range("Vector::at");
        return data_[i];
    }

    T &operator[](std::size_t i) noexcept { return data_[i]; }
    const T &operator[](std::size_t i) const noexcept { return data_[i]; }
    std::size_t size() const noexcept { return size_; }
    std::size_t capacity() const noexcept { return cap_; }
    bool empty() const noexcept { return size_ == 0; }
    T *begin() noexcept { return data_; }
    T *end() noexcept { return data_ + size_; }
    const T *begin() const noexcept { return data_; }
    const T *end() const noexcept { return data_ + size_; }

private:
    T *data_ = nullptr;
    std::size_t size_ = 0;
    std::size_t cap_ = 0;
};
