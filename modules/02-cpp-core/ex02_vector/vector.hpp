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

    // TODO: implement every member below. Start with reserve() + emplace_back(),
    //       then the destructor, then copy/move. Run under MODE=asan.
    explicit Vector(std::size_t n, const T &value = T()) { (void)n; (void)value; }
    ~Vector() {}
    Vector(const Vector &other) { (void)other; }
    Vector(Vector &&other) noexcept { (void)other; }
    Vector &operator=(Vector other) noexcept { (void)other; return *this; }
    void swap(Vector &other) noexcept { (void)other; }
    void reserve(std::size_t new_cap) { (void)new_cap; }
    template <typename... Args>
    T &emplace_back(Args &&...args) { throw std::logic_error("TODO emplace_back"); }
    void push_back(const T &v) { emplace_back(v); }
    void push_back(T &&v) { emplace_back(std::move(v)); }
    void pop_back() {}
    void clear() noexcept {}
    T &at(std::size_t i) { throw std::out_of_range("TODO at"); }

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
