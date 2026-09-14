// ex07_function — type erasure: how std::function holds "any callable".
//
// Lesson: docs/cpp/04-templates.md (section 11) and docs/cpp/02-object-model.md (section 6).
//
// A lambda's type is unique and unnamed, so how can one `Function<int(int)>`
// variable hold a lambda, a function pointer, and a functor? TYPE ERASURE:
//
//   1. A constructor TEMPLATE sees the concrete type F once, at the point of
//      construction.
//   2. It stores the F somewhere untyped (raw bytes).
//   3. It records a table of function pointers that were instantiated FOR F:
//      how to call it, copy it, move it and destroy it.
//   4. From then on, Function only talks to the F through that table.
//
// That table is a hand-rolled vtable. A virtual base class `struct Callable {
// virtual R call(Args...) = 0; ... }` plus a template subclass does the same
// job. The manual version is what libstdc++, libc++ and folly use, because it
// avoids a heap allocation for the "concept" object and lets us control layout.
//
// SMALL BUFFER OPTIMISATION (SBO). Most lambdas capture a pointer or two. So
// keep a few words of inline storage, and heap-allocate only if F is too big,
// over-aligned, or has a move constructor that can throw. (Moving a Function
// must be noexcept, and relocating an inline F calls F's move constructor.)
//
//     buf_:  kBufSize bytes, aligned for max_align_t
//            small F: the F object itself lives in buf_
//            large F: buf_ holds an F* to a heap-allocated F
//     vt_:   const VTable*, nullptr when empty
//
// Semantics (match std::function):
//   - Copyable: copying copies the stored callable (each copy has its own state).
//   - Moving leaves the source EMPTY, and never allocates.
//   - Calling an empty Function throws std::bad_function_call.
//   - operator() is const but may call a mutable lambda (std::function does
//     exactly this; it's a known wart).
//   - The converting constructor must not hijack copy construction: constrain
//     it with enable_if so that F isn't Function itself, and so that F is
//     callable with Args... returning something convertible to R.
//
// Cost model to know for interviews: a std::function call is an indirect call
// the compiler usually can't inline. Constructing one from a large lambda
// allocates. Prefer a template parameter (`template <class F> void run(F f)`)
// when you don't need to STORE callables of different types.
#pragma once

#include <cstddef>
#include <functional> // std::bad_function_call, std::invoke
#include <new>
#include <type_traits>
#include <utility>

template <typename Signature>
class Function; // undefined: only the R(Args...) specialisation below exists

template <typename R, typename... Args>
class Function<R(Args...)> {
public:
    static constexpr std::size_t kBufSize = 3 * sizeof(void *);

    Function() noexcept = default;
    Function(std::nullptr_t) noexcept {}

    // TODO: constrain with enable_if: D is not Function, and
    //       std::is_invocable_r_v<R, D &, Args...>. Without the first condition,
    //       copying a non-const Function lvalue picks THIS constructor (F = Function&
    //       is a better match than const Function&).
    template <typename F, typename D = std::decay_t<F>>
    Function(F &&f)
    {
        // TODO: if stored_inline<D>(), placement-new a D into buf_; otherwise
        //       placement-new a D* pointing at `new D(...)`. Then vt_ = &kVTableFor<D>.
        //       Use `if constexpr`, or the untaken branch is still compiled.
        (void)f;
    }

    Function(const Function &other)
    {
        // TODO: if other has a callable, copy it via other.vt_->copy.
        (void)other;
    }

    Function(Function &&other) noexcept
    {
        // TODO: relocate, then other.vt_ = nullptr.
        (void)other;
    }

    ~Function() { reset(); }

    Function &operator=(const Function &other)
    {
        // TODO: copy into a temporary, then move-assign from it.
        (void)other;
        return *this;
    }

    Function &operator=(Function &&other) noexcept
    {
        // TODO: self-check, reset(), relocate.
        (void)other;
        return *this;
    }

    Function &operator=(std::nullptr_t) noexcept
    {
        reset();
        return *this;
    }

    // TODO: same constraint as the converting constructor.
    template <typename F, typename D = std::decay_t<F>>
    Function &operator=(F &&f)
    {
        return *this = Function(std::forward<F>(f));
    }

    R operator()(Args... args) const
    {
        // TODO: throw std::bad_function_call if empty, else
        //       vt_->invoke(&buf_, std::forward<Args>(args)...).
        ((void)args, ...);
        throw std::bad_function_call();
    }

    explicit operator bool() const noexcept { return vt_ != nullptr; }

    // True if the callable lives in the inline buffer. For tests.
    bool is_inline() const noexcept { return vt_ && vt_->is_inline; }

private:
    struct VTable {
        R (*invoke)(void *storage, Args &&...args);
        void (*copy)(const void *src_storage, void *dst_storage);        // copy-construct into dst
        void (*relocate)(void *src_storage, void *dst_storage) noexcept; // move into dst, destroy src
        void (*destroy)(void *storage) noexcept;
        bool is_inline;
    };

    template <typename D>
    static constexpr bool stored_inline()
    {
        // TODO: fits in kBufSize, alignment <= max_align_t, nothrow move constructible.
        return false;
    }

    // Operations for a D stored directly in the buffer.
    // TODO: implement invoke / copy / relocate / destroy with placement new and
    //       explicit destructor calls. (When R is void, `return static_cast<R>(...)`
    //       discards the callable's result.)
    template <typename D>
    struct InlineOps {
    };

    // Operations for a D on the heap; the buffer holds a D*.
    // TODO: same four operations. relocate only moves the pointer.
    template <typename D>
    struct HeapOps {
    };

    // TODO: return a VTable filled with InlineOps<D> or HeapOps<D> function pointers.
    template <typename D>
    static VTable make_vtable()
    {
        return {nullptr, nullptr, nullptr, nullptr, false};
    }

    // One table per stored type, shared by every Function holding that type.
    template <typename D>
    static inline const VTable kVTableFor = make_vtable<D>();

    void reset() noexcept
    {
        // TODO: destroy the callable (if any) and clear vt_.
    }

    // mutable: operator() is const, but the stored callable may be a mutable lambda.
    mutable std::aligned_storage_t<kBufSize, alignof(std::max_align_t)> buf_;
    const VTable *vt_ = nullptr;
};
