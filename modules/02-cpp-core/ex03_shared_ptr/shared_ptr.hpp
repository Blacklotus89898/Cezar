// ex03_shared_ptr — reference counting that is safe across threads, plus weak refs.
//
// Layout: every SharedPtr/WeakPtr points at one heap "control block":
//
//     struct Ctrl { atomic<long> strong; atomic<long> weak; T *ptr; };
//
// Counting convention (same as libstdc++):
//   strong = number of SharedPtr owners.
//   weak   = number of WeakPtr owners + 1 while strong > 0 (the strong owners
//            collectively hold one weak reference).
//   strong 1→0 : delete the T, then drop that collective weak ref.
//   weak   1→0 : delete the control block.
//
// Thread-safety guarantee (same as std::shared_ptr): the COUNTS are thread-safe,
// so different threads may copy/destroy different SharedPtr instances that share
// a control block. A single SharedPtr instance is NOT safe to mutate from two
// threads — that needs a mutex (or std::atomic<std::shared_ptr>).
//
// WeakPtr::lock() is the interesting part: you may only increment `strong` if it
// is not already 0 (resurrecting a dead object is a use-after-free). A plain
// load-then-store races; use a compare_exchange loop.
#pragma once

#include <atomic>
#include <utility>

template <typename T>
class WeakPtr;

namespace detail {
template <typename T>
struct Ctrl {
    std::atomic<long> strong{1};
    std::atomic<long> weak{1};
    T *ptr;
    explicit Ctrl(T *p) : ptr(p) {}
};
} // namespace detail

template <typename T>
class SharedPtr {
public:
    SharedPtr() noexcept = default;

    // Takes ownership. (If allocating the control block throws, delete p.)
    explicit SharedPtr(T *p)
    {
        if (!p)
            return;
        try {
            ctrl_ = new detail::Ctrl<T>(p);
        } catch (...) {
            delete p;
            throw;
        }
    }

    // TODO: destructor, copy ctor, move ctor, assignment, reset, swap, get, use_count.
    //       Remember: whoever takes `strong` from 1 to 0 deletes the object,
    //       then gives up the collective weak reference.
    ~SharedPtr() {}
    SharedPtr(const SharedPtr &o) noexcept { (void)o; }
    SharedPtr(SharedPtr &&o) noexcept { (void)o; }
    SharedPtr &operator=(SharedPtr o) noexcept { (void)o; return *this; }
    void reset() noexcept {}
    void swap(SharedPtr &o) noexcept { (void)o; }
    T *get() const noexcept { return nullptr; }
    long use_count() const noexcept { return 0; }

    T &operator*() const noexcept { return *get(); }
    T *operator->() const noexcept { return get(); }
    explicit operator bool() const noexcept { return get() != nullptr; }

private:
    friend class WeakPtr<T>;
    explicit SharedPtr(detail::Ctrl<T> *c) noexcept : ctrl_(c) {} // adopts one strong ref


    detail::Ctrl<T> *ctrl_ = nullptr;
};

template <typename T>
class WeakPtr {
public:
    WeakPtr() noexcept = default;

    // TODO: all of these. lock() must never increment a strong count of 0.
    WeakPtr(const SharedPtr<T> &s) noexcept { (void)s; }
    WeakPtr(const WeakPtr &o) noexcept { (void)o; }
    WeakPtr &operator=(WeakPtr o) noexcept { (void)o; return *this; }
    ~WeakPtr() {}
    long use_count() const noexcept { return 0; }
    bool expired() const noexcept { return true; }
    SharedPtr<T> lock() const noexcept { return SharedPtr<T>(); }

private:
    detail::Ctrl<T> *ctrl_ = nullptr;
};

template <typename T, typename... Args>
SharedPtr<T> make_shared_ptr(Args &&...args)
{
    return SharedPtr<T>(new T(std::forward<Args>(args)...));
}
