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

    ~SharedPtr() { release(); }

    SharedPtr(const SharedPtr &o) noexcept : ctrl_(o.ctrl_)
    {
        if (ctrl_)
            ctrl_->strong.fetch_add(1, std::memory_order_relaxed);
    }

    SharedPtr(SharedPtr &&o) noexcept : ctrl_(std::exchange(o.ctrl_, nullptr)) {}

    SharedPtr &operator=(SharedPtr o) noexcept // copy-and-swap handles self-assign
    {
        std::swap(ctrl_, o.ctrl_);
        return *this;
    }

    void reset() noexcept { SharedPtr().swap(*this); }
    void swap(SharedPtr &o) noexcept { std::swap(ctrl_, o.ctrl_); }

    T *get() const noexcept { return ctrl_ ? ctrl_->ptr : nullptr; }
    long use_count() const noexcept { return ctrl_ ? ctrl_->strong.load() : 0; }

    T &operator*() const noexcept { return *get(); }
    T *operator->() const noexcept { return get(); }
    explicit operator bool() const noexcept { return get() != nullptr; }

private:
    friend class WeakPtr<T>;
    explicit SharedPtr(detail::Ctrl<T> *c) noexcept : ctrl_(c) {} // adopts one strong ref

    void release() noexcept
    {
        detail::Ctrl<T> *c = std::exchange(ctrl_, nullptr);
        if (!c)
            return;
        if (c->strong.fetch_sub(1) == 1) { // we took it to zero
            delete c->ptr;
            c->ptr = nullptr;
            if (c->weak.fetch_sub(1) == 1)
                delete c;
        }
    }

    detail::Ctrl<T> *ctrl_ = nullptr;
};

template <typename T>
class WeakPtr {
public:
    WeakPtr() noexcept = default;

    WeakPtr(const SharedPtr<T> &s) noexcept : ctrl_(s.ctrl_)
    {
        if (ctrl_)
            ctrl_->weak.fetch_add(1);
    }

    WeakPtr(const WeakPtr &o) noexcept : ctrl_(o.ctrl_)
    {
        if (ctrl_)
            ctrl_->weak.fetch_add(1);
    }

    WeakPtr &operator=(WeakPtr o) noexcept
    {
        std::swap(ctrl_, o.ctrl_);
        return *this;
    }

    ~WeakPtr()
    {
        if (ctrl_ && ctrl_->weak.fetch_sub(1) == 1)
            delete ctrl_;
    }

    long use_count() const noexcept { return ctrl_ ? ctrl_->strong.load() : 0; }
    bool expired() const noexcept { return use_count() == 0; }

    SharedPtr<T> lock() const noexcept
    {
        if (!ctrl_)
            return SharedPtr<T>();
        long s = ctrl_->strong.load();
        while (s != 0) {
            // On failure, compare_exchange_weak reloads s with the current value.
            if (ctrl_->strong.compare_exchange_weak(s, s + 1))
                return SharedPtr<T>(ctrl_);
        }
        return SharedPtr<T>();
    }

private:
    detail::Ctrl<T> *ctrl_ = nullptr;
};

template <typename T, typename... Args>
SharedPtr<T> make_shared_ptr(Args &&...args)
{
    return SharedPtr<T>(new T(std::forward<Args>(args)...));
}
