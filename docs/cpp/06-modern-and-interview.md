# C6: Modern C++ (C++20/23) and the master question bank

**Prepares you for:** the interview itself.
**Assumes:** everything before it. Compile this lesson's examples with `-std=c++20` (gcc 11 on this machine supports concepts, ranges, coroutines, `<=>`, `span`, `jthread`, `source_location` and `<bit>`, but **not** `std::format`, which needs gcc 13).

The first half is what's new: enough to use C++20 fluently and to name the C++23 features. The second half
is the **question bank**: 60 questions with model answers across the whole track, 12 "what does this print
or what's wrong" drills, and 6 design prompts. Run it as a mock interview, out loud, with a timer.

**Contents**
1. [What arrived when: C++11 → C++23](#1-what-arrived-when)
2. [Concepts](#2-concepts)
3. [Ranges and views](#3-ranges-and-views)
4. [Three-way comparison `<=>`](#4-three-way-comparison)
5. [Everyday C++20 library additions](#5-everyday-c20-library-additions)
6. [Coroutines](#6-coroutines)
7. [Modules, and C++23 highlights](#7-modules-and-c23-highlights)
8. [How to run a mock interview](#8-how-to-run-a-mock-interview)
9. [Question bank with model answers](#9-question-bank-with-model-answers)
10. [Code-reading drills](#10-code-reading-drills)
11. [Design prompts](#11-design-prompts)

---

## 1. What arrived when

Interviewers ask "what's your favourite C++17 feature", and codebases pin standards. Know roughly what came when.

| Standard | Headline features |
|---|---|
| **C++11** (the big one) | move semantics, rvalue references, `auto`, lambdas, `unique_ptr`/`shared_ptr`, range-for, `nullptr`, `constexpr`, `enum class`, variadic templates, `std::thread`/`mutex`/`atomic`, `unordered_map`, `override`/`final`, `= default`/`= delete`, uniform init, `noexcept`, thread-safe statics |
| **C++14** | generic lambdas, `make_unique`, return type deduction, init-captures, relaxed `constexpr`, `shared_timed_mutex`, binary literals and `'` digit separators |
| **C++17** | structured bindings, `if`/`switch` with initialiser, `if constexpr`, `optional`/`variant`/`any`/`string_view`, guaranteed copy elision, CTAD, fold expressions, `inline` variables, nested namespaces, `[[nodiscard]]`/`[[maybe_unused]]`/`[[fallthrough]]`, `std::filesystem`, parallel algorithms, `pmr`, `try_emplace` |
| **C++20** (the other big one) | **concepts, ranges, coroutines, modules**, `<=>`, designated initialisers, `span`, `jthread` + `stop_token`, `format`, `constinit`, `source_location`, `<bit>`, `latch`/`semaphore`, `atomic::wait`, `contains`/`starts_with`/`erase_if`, `[[likely]]`, `std::bit_cast` |
| **C++23** | `std::expected`, deducing `this`, `std::print`, `ranges::to`, `flat_map`/`flat_set`, `mdspan`, `move_only_function`, `std::byteswap`, `std::unreachable`, `import std;`, `views::zip`/`enumerate`/`chunk` |

Compiler support lags the standard, especially for the library. Check cppreference's "compiler support" page before relying on a feature.

---

## 2. Concepts

A **concept** is a named compile-time predicate on types. Constraining a template with it moves errors to the call site and makes them readable.

```cpp
#include <concepts>

template <typename T>
concept Numeric = std::integral<T> || std::floating_point<T>;

template <typename C>
concept Container = requires(C c, const C cc) {
    typename C::value_type;                       // nested type exists
    { cc.size() } -> std::convertible_to<std::size_t>;   // expression valid, result type constrained
    c.begin(); c.end();                           // expressions valid
};

// Four equivalent ways to constrain
template <Numeric T> T twice(T x) { return x * 2; }
template <typename T> requires Numeric<T> T twice2(T x) { return x * 2; }
template <typename T> T twice3(T x) requires Numeric<T> { return x * 2; }
auto twice4(Numeric auto x) { return x * 2; }      // abbreviated function template

twice(std::string("x"));   // error: "constraints not satisfied ... std::string does not satisfy Numeric"
```

**Overloading on concepts:** when several constrained overloads match, the **more constrained** one wins
(subsumption), so no `enable_if` tricks are needed:
```cpp
void advance(std::input_iterator auto &it, long n)         { while (n--) ++it; }
void advance(std::random_access_iterator auto &it, long n) { it += n; }   // preferred when both match
```

**Standard concepts worth knowing:** `same_as`, `convertible_to`, `derived_from`, `integral`, `floating_point`,
`copyable`, `movable`, `regular`, `equality_comparable`, `totally_ordered`, `invocable`, `predicate`, and the iterator
and range ones (`input_iterator`, `random_access_iterator`, `ranges::range`, `ranges::contiguous_range`).

**vs SFINAE:** the same power, but readable, it composes with `&&`/`||`, subsumption orders overloads, and the diagnostics are short.
`requires` clauses can also constrain **non-template members of class templates**, including special member functions (C4 §10).

---

## 3. Ranges and views

```cpp
#include <algorithm>
#include <ranges>
#include <vector>

struct Route { std::uint32_t prefix; int metric; bool active; };
std::vector<Route> routes = /* ... */;

std::ranges::sort(routes, {}, &Route::metric);                 // pass the container; {} = std::less; projection
auto it = std::ranges::find(routes, 10, &Route::metric);       // find by member

auto cheap = routes
           | std::views::filter([](const Route &r) { return r.active; })
           | std::views::transform(&Route::metric)
           | std::views::take(5);                              // LAZY: nothing runs yet
for (int m : cheap) std::printf("%d\n", m);                    // elements computed on demand

for (int i : std::views::iota(0, 10) | std::views::reverse) {}   // 9..0
for (auto [k, v] : map_of_counts) {}                             // (and views::keys / views::values)
```

**Mental model:** a *range* is anything with `begin`/`end`. A *view* is a cheap-to-copy range that usually doesn't
own its elements, and adaptors compose lazily. A pipeline is a nest of small iterator wrappers, and it usually optimises to the hand-written loop.

**Traps**
- Views hold references into their source, so returning a view of a local container **dangles**.
- `std::ranges::find(make_vector(), 3)` returns `std::ranges::dangling` instead of an iterator into a destroyed temporary. That's a compile error when used, which is a feature.
- Some views (like `filter`) cache `begin()`, so they aren't `const`-iterable and mutating the underlying elements through them can break their invariants.
- Collecting into a container: C++23 `std::ranges::to<std::vector>()`. In C++20, construct from `begin`/`end` of a common view, or loop with `push_back`.

---

## 4. Three-way comparison

```cpp
#include <compare>

struct Version {
    int major, minor, patch;
    auto operator<=>(const Version &) const = default;   // memberwise, lexicographic
    // a defaulted <=> also implicitly defaults ==, so all six comparisons work
};
Version{1, 2, 3} < Version{1, 10, 0};    // true

struct CaseInsensitive {
    std::string s;
    std::weak_ordering operator<=>(const CaseInsensitive &o) const { /* compare lowercase */ return std::weak_ordering::equivalent; }
    bool operator==(const CaseInsensitive &o) const;     // custom <=> does NOT generate ==: write it
};
```

| Category | Meaning | Example |
|---|---|---|
| `std::strong_ordering` | equal values are indistinguishable | integers, `Version` |
| `std::weak_ordering` | equivalent values may differ | case-insensitive strings |
| `std::partial_ordering` | some values are incomparable | `double` (NaN) |

**Rewritten expressions:** the compiler rewrites `a < b` as `(a <=> b) < 0`, and `a != b` as `!(a == b)`. It also tries
the reversed operands, so you write one operator and get symmetric mixed-type comparisons. `==` is separate from `<=>` for
performance: `==` on strings can check the lengths first, while `<=>` can't.

---

## 5. Everyday C++20 library additions

```cpp
// std::span: a non-owning view of contiguous elements (pointer + size). The C++ answer to (ptr, len)
std::uint16_t checksum(std::span<const std::uint8_t> bytes);
std::array<std::uint8_t, 20> hdr; std::vector<std::uint8_t> pkt; std::uint8_t raw[64];
checksum(hdr); checksum(pkt); checksum(raw); checksum({pkt.data() + 14, 20});
std::span<const std::uint8_t, 20> fixed(hdr);           // static extent: the size is part of the type

// <bit>
std::popcount(0b1011u);          // 3
std::countl_zero(1u);            // 31
std::bit_width(1500u);           // 11
std::has_single_bit(64u);        // true: a power of two
std::bit_ceil(100u);             // 128
std::endian::native == std::endian::little;

// Threads with cooperative cancellation; jthread joins in its destructor
std::jthread worker([](std::stop_token st) {
    while (!st.stop_requested()) poll_once();
});                              // ~jthread: request_stop() then join()

// Containers and strings
if (m.contains(key)) {}
if (name.starts_with("eth")) {}
std::erase_if(vec, [](const auto &x) { return x.dead; });

// Misc
constinit static int counter = 0;                                // guaranteed static (compile-time) init
void log(std::string_view msg, std::source_location loc = std::source_location::current());
struct Opts { int mtu = 1500; bool jumbo = false; };
Opts o{.mtu = 9000, .jumbo = true};                              // designated initialisers
std::string s = std::format("{}:{}", host, port);                // gcc 13+, clang 17+
```

---

## 6. Coroutines

A **coroutine** is a function that can **suspend** and later **resume**, keeping its local state in a
heap-allocated *coroutine frame*. Any function using `co_await`, `co_yield` or `co_return` is one. C++20 gives the
*machinery*: you (or a library) supply a return type whose nested `promise_type` defines the behaviour.

```cpp
#include <coroutine>
#include <utility>

template <typename T>
class Generator {
public:
    struct promise_type {
        T current;
        Generator get_return_object() { return Generator{std::coroutine_handle<promise_type>::from_promise(*this)}; }
        std::suspend_always initial_suspend() noexcept { return {}; }   // lazy: don't run until asked
        std::suspend_always final_suspend() noexcept { return {}; }     // stay alive so we can read done()
        std::suspend_always yield_value(T v) { current = std::move(v); return {}; }
        void return_void() {}
        void unhandled_exception() { throw; }
    };

    explicit Generator(std::coroutine_handle<promise_type> h) : h_(h) {}
    Generator(Generator &&o) noexcept : h_(std::exchange(o.h_, {})) {}
    Generator(const Generator &) = delete;
    ~Generator() { if (h_) h_.destroy(); }                              // RAII for the frame

    bool next() { h_.resume(); return !h_.done(); }
    const T &value() const { return h_.promise().current; }

private:
    std::coroutine_handle<promise_type> h_;
};

Generator<std::uint32_t> fib() {
    std::uint32_t a = 0, b = 1;
    for (;;) { co_yield a; a = std::exchange(b, a + b); }   // infinite, but lazy
}

int main() {
    auto g = fib();
    for (int i = 0; i < 10 && g.next(); ++i) std::printf("%u ", g.value());
}
```

**What to be able to say**
- **Stackless:** only the coroutine's own frame is saved, not the caller's stack, so a coroutine can suspend only at its own `co_` expressions. That makes it cheap (a frame is a few hundred bytes), unlike stackful fibers.
- **Uses:** generators (C++23 `std::generator`), async I/O (`co_await socket.read()` in Asio, cppcoro, folly::coro) instead of callback chains, and state machines (protocol parsers).
- **Costs:** a frame allocation per call (compilers can elide it when the lifetime is provably nested: HALO), and an indirect call on resume.
- **Traps:** parameters taken **by reference** dangle if the coroutine outlives the caller's arguments (take them by value), and so does capturing `this`. Lambda coroutines with captures dangle when the lambda object dies.

---

## 7. Modules, and C++23 highlights

**Modules (C++20)** replace textual `#include` with compiled interfaces:
```cpp
// net.cppm
export module net;
export int checksum(std::span<const std::uint8_t>);
// main.cpp
import net;
import std;                     // C++23: the whole standard library as one module
```
The benefits are faster builds (each module is parsed once), no macro leakage, and no include-order dependence. Build system
support (CMake 3.28+) and compiler maturity have only recently become usable, and most codebases still use headers.

**C++23 features to be able to name and sketch**
```cpp
std::expected<Config, std::string> load(std::string_view path);   // value or error, no exceptions
auto cfg = load("r1.conf").and_then(validate).transform(apply);   // monadic chaining

struct Node {                                                     // deducing this: one function for const/non-const/&&
    template <typename Self> auto &&child(this Self &&self, int i) { return std::forward<Self>(self).kids[i]; }
};

std::print("{} routes\n", n);                                     // formatted output to stdout
auto v = view | std::ranges::to<std::vector>();                   // collect a view
std::flat_map<int, Route> fib;                                    // sorted vectors with a map interface
std::move_only_function<void()> task = [p = std::make_unique<Job>()] { p->run(); };
std::unreachable();                                               // UB if reached: an optimisation hint
```

---

## 8. How to run a mock interview

1. **Timebox:** 60 seconds per conceptual answer, 5 minutes per code-reading drill, 20 minutes per design prompt.
2. **Out loud, recorded.** Listen back: every "um, basically" is a place your understanding is thin.
3. **Structure each answer:** *definition in one sentence* → *mechanism* (what the compiler or runtime does) → *consequence or cost* → *example*.
4. **Mark each question** ✅ fluent / 🟡 slow / ❌ wrong. Reread the lesson sections behind 🟡 and ❌, and redo them in two days.
5. **Say the trade-off unprompted.** "`unordered_map`: average O(1), but node-based, so pointer-chasing, and rehashing invalidates iterators" beats "O(1)".
6. **Coding rounds in C++:** state complexities, use `const auto&`, `reserve()` when the size is known, prefer algorithms, and mention edge cases (empty input, overflow, duplicates) before being asked.

---

## 9. Question bank with model answers

Answer first, then open the model answer. Section references point at the lesson that teaches it.

### Fundamentals (C1)

<details><summary><b>Q1.</b> What does the linker do, and what causes "undefined reference" vs "multiple definition"?</summary>

It resolves each TU's undefined symbols against the definitions in all object files and libraries.
"Undefined reference": something was declared and used, but no linked object defines it (a missing `.cpp`, a missing
library, a signature mismatch, a template defined only in a `.cpp`, a missing `extern "C"`). "Multiple definition": a
non-inline function or variable defined in a header included by several TUs. Fix it with `inline`, or by moving the definition to one `.cpp`.
</details>

<details><summary><b>Q2.</b> Why is `for (size_t i = v.size() - 1; i >= 0; --i)` broken?</summary>

`size_t` is unsigned, so `i >= 0` is always true and `--i` from 0 wraps to `SIZE_MAX`: an infinite loop and
out-of-bounds access. If `v` is empty, `v.size() - 1` is already `SIZE_MAX`. Use `for (size_t i = v.size(); i-- > 0;)` or reverse iterators.
</details>

<details><summary><b>Q3.</b> Pointer vs reference?</summary>

A reference is an alias that must be bound at initialisation, can't be reseated, can't be null (in a valid program) and has no
arithmetic. A pointer is an object holding an address: nullable, reseatable, supports arithmetic. Use references for parameters that must
refer to something, and pointers when "no object" is meaningful, when reseating, or at C boundaries.
</details>

<details><summary><b>Q4.</b> How do you pass a `std::string` that a function will store?</summary>

By value, then `std::move` it into the member. An lvalue argument costs one copy (unavoidable), and an rvalue costs only moves.
The alternative, a `const&` overload plus a `&&` overload, is marginally cheaper but doubles the code.
</details>

<details><summary><b>Q5.</b> What is `std::string_view` and when is it dangerous?</summary>

A non-owning `(const char*, size_t)` view. It's cheap to pass by value and accepts every string-like source without allocating.
It's dangerous when it outlives its source: storing one as a member, returning one into a local or temporary, or building one from a
temporary `std::string`. It's not null-terminated, so `data()` isn't a C string.
</details>

<details><summary><b>Q6.</b> When is a function-local `static` initialised? Is that thread-safe?</summary>

The first time control passes through its declaration. Since C++11, initialisation is thread-safe: concurrent callers wait (compilers
use a guard variable and a lock, `__cxa_guard_acquire`). It's destroyed at exit, in reverse order of construction. Accessing it after it has been destroyed, from another static's destructor, is UB.
</details>

<details><summary><b>Q7.</b> Why should `operator+` be a non-member but `operator+=` a member?</summary>

`+=` modifies the left operand, so it belongs to the class. A non-member `+` lets implicit conversions apply to **both**
operands, so `1 + r` works as well as `r + 1`. It's written as `T operator+(T lhs, const T &rhs) { return lhs += rhs; }`.
</details>

<details><summary><b>Q8.</b> Why catch exceptions by `const&`?</summary>

Catching by value copies the exception (which could itself throw) and **slices** derived exceptions to the base type, losing the
dynamic type and its `what()` override. A reference avoids both, and `const` because handlers rarely modify it.
</details>

### Object lifetime, copy and move (Lesson 02, C2)

<details><summary><b>Q9.</b> What's RAII? Name three standard examples.</summary>

Tie a resource's lifetime to an object: acquire in the constructor, release in the destructor. The destructor runs on every scope
exit (return, break, exception), so no path leaks. Examples: `std::unique_ptr` (memory), `std::lock_guard` (mutex),
`std::fstream` (file), `std::jthread` (thread join), `std::vector` (a buffer).
</details>

<details><summary><b>Q10.</b> Rule of 0/3/5?</summary>

If a class manages a resource directly, it needs a custom destructor, copy constructor and copy assignment (3), plus move constructor and move assignment (5).
Rule of zero: design classes so they manage nothing directly (members like `vector` and `unique_ptr` do it), and declare none of the
special members. Only low-level resource wrappers should need the five.
</details>

<details><summary><b>Q11.</b> What does `std::move` do? What state is a moved-from object in?</summary>

It's only a cast to an rvalue reference (`static_cast<T&&>`), which makes overload resolution pick move operations. It moves nothing by itself.
A moved-from standard library object is in a "valid but unspecified" state: you may destroy it or assign to it, and anything else depends on the
type (`unique_ptr` and `vector` guarantee empty; `std::string` usually is, but that's unspecified).
</details>

<details><summary><b>Q12.</b> Why should move constructors be `noexcept`?</summary>

`std::vector` reallocation must give the strong exception guarantee. If an element's move could throw half-way, the old buffer would
already be partly moved-from. So it uses `std::move_if_noexcept`: without `noexcept` it **copies** every element. The same applies to other
strong-guarantee operations.
</details>

<details><summary><b>Q13.</b> If you declare only a destructor, what happens to moves?</summary>

The move constructor and move assignment are not declared, so rvalues bind to the (still generated, deprecated) copy
operations. The class compiles, and every "move" silently copies. Fix it by defaulting all five explicitly, or remove the destructor.
</details>

<details><summary><b>Q14.</b> What is the small-string optimisation, and what does it imply for moves?</summary>

Short strings (15 chars in libstdc++, 22 in libc++) are stored inside the string object, avoiding allocation. Implications: moving a
short string copies its bytes (there's no pointer to steal), `sizeof(std::string)` is 24–32 bytes, and with libstdc++ the object contains a pointer
to itself, so it's not trivially relocatable and every special member must re-point it.
</details>

<details><summary><b>Q15.</b> What is copy elision? What's guaranteed in C++17?</summary>

Constructing an object directly in its final location, skipping copies and moves. Since C++17, initialising from a **prvalue** of the same type
(`T x = T();`, `return T();`) is guaranteed: no copy or move constructor needs to exist. NRVO (returning a named local) is permitted but not
guaranteed, and if it isn't done the return is an implicit move. `return std::move(local)` prevents NRVO.
</details>

<details><summary><b>Q16.</b> `unique_ptr` vs `shared_ptr` vs `weak_ptr`?</summary>

`unique_ptr`: sole ownership, move-only, the size of a pointer (with an empty deleter), zero overhead. `shared_ptr`: shared ownership through a
control block with atomic strong and weak counts, two pointers wide, and copying costs atomic operations. `make_shared` uses one allocation for object and
control block. `weak_ptr`: non-owning observer of a `shared_ptr`-managed object. `lock()` it to get a `shared_ptr` or null. It breaks
cycles (parent owns child with `shared_ptr`, child points back with `weak_ptr`) and suits caches.
</details>

<details><summary><b>Q17.</b> Is `shared_ptr` thread-safe?</summary>

The **control block** is: copying and destroying different `shared_ptr` instances that share an object, from different threads, is safe. The **same
`shared_ptr` instance** read and written concurrently is not (use `std::atomic<std::shared_ptr<T>>` in C++20). The **pointee** isn't
protected at all: that's your synchronisation.
</details>

<details><summary><b>Q18.</b> What happens if a constructor throws?</summary>

The object never existed, so **its destructor doesn't run**. Already-constructed members and bases *are* destroyed, in reverse order. Memory from a
`new` expression is freed automatically. This is why raw resources acquired in a constructor body leak if a later statement throws, and
why you hold each resource in its own RAII member.
</details>

### Object model and polymorphism (C2)

<details><summary><b>Q19.</b> How does a virtual call work?</summary>

Each polymorphic class has a vtable (a static array of function pointers), and each object holds a vptr to its class's vtable. `p->f()`
loads the vptr, loads the slot for `f`, and calls indirectly. The overhead is small by itself. The real cost is lost inlining, plus the extra 8 bytes
per object and possible branch mispredictions. `final` and whole-program knowledge enable devirtualisation.
</details>

<details><summary><b>Q20.</b> Why does a base class need a virtual destructor?</summary>

`delete base_ptr;` on a derived object calls the destructor through the static type. Without `virtual`, only `~Base` runs (formally UB): derived members
leak, and with multiple inheritance even the wrong address is freed. The rule: a public base meant for polymorphic deletion gets a public virtual destructor; otherwise
make the destructor protected and non-virtual.
</details>

<details><summary><b>Q21.</b> What happens if you call a virtual function in a constructor?</summary>

Dispatch goes to the version for the class whose constructor is running. During `Base::Base()`, the object's dynamic type **is** `Base`,
because the derived part isn't constructed yet. A pure virtual call there is UB, and typically aborts with "pure virtual method called". The same holds in destructors.
</details>

<details><summary><b>Q22.</b> What's object slicing?</summary>

Copying a derived object into a base object (by value) copies only the base subobject, and the result is a plain `Base` with Base's vtable.
It happens with pass-by-value parameters, `vector<Base>`, catch-by-value, and assignment. Polymorphism requires references or pointers.
</details>

<details><summary><b>Q23.</b> Virtual functions vs templates vs `std::variant` vs type erasure?</summary>

Virtual: an open set of types, runtime dispatch, needs inheritance and usually heap plus pointers. Templates: compile-time, fastest (inlined), no
runtime heterogeneity, and costs compile time and binary size. `variant`: a closed set of types, value semantics, no heap, and missing cases are compile errors
with `visit`. Adding an operation is easy, adding a type touches every visitor. Type erasure (`std::function`): an open set without
inheritance, value semantics, an indirect call, and it may allocate.
</details>

<details><summary><b>Q24.</b> Why is the struct `{char; double; char;}` 24 bytes?</summary>

`double` needs 8-byte alignment: `char`(1) + padding(7) + `double`(8) + `char`(1) + tail padding(7), with the size rounded to a multiple
of 8. Reordering to `{double; char; char;}` gives 16. Order members by decreasing alignment.
</details>

<details><summary><b>Q25.</b> What is pImpl, and what's the classic compile error with it?</summary>

Pointer to implementation: the public class holds `std::unique_ptr<Impl>`, and `Impl` is defined only in the `.cpp`. It gives compile
firewalls and a stable ABI, at the cost of an allocation and an indirection. The error: the destructor is implicitly defined in the header, where `Impl` is
incomplete, so `unique_ptr`'s deleter can't `delete` it. Declare `~Widget();` in the header and `= default` it in the `.cpp`.
</details>

### STL (C3)

<details><summary><b>Q26.</b> Why prefer `vector` even when inserting in the middle?</summary>

Contiguity: iteration and search are cache-friendly and prefetchable, while a list costs a cache miss per node plus an allocation per insert. Finding the
insert position in a list is itself O(n) of pointer chasing. For small-to-medium n (often thousands), a vector's `memmove` beats a list end to end. Use a
list when you need stable iterators or O(1) splice given an iterator.
</details>

<details><summary><b>Q27.</b> Give the iterator invalidation rules for `vector` and `unordered_map`.</summary>

`vector`: an insertion that reallocates invalidates everything; otherwise positions at or after the insertion point. Erase invalidates at or after the erased position.
`unordered_map`: insertion that triggers a rehash invalidates all iterators, but **not** references or pointers (nodes don't move). Erase invalidates only the erased elements.
</details>

<details><summary><b>Q28.</b> How is `std::unordered_map` implemented, and why is it slower than absl's flat map?</summary>

Separate chaining: a bucket array plus one heap node per element (libstdc++ threads all nodes through one singly linked list). The standard requires
reference stability across rehash and exposes a bucket API, which forces node allocation. Flat maps store elements in one array with open addressing,
getting one cache-friendly probe and no per-element allocation, at the cost of reference stability.
</details>

<details><summary><b>Q29.</b> Design an O(1) LRU cache.</summary>

`std::list<pair<K,V>>` in recency order, plus `std::unordered_map<K, list::iterator>`. `get`: look up the iterator, `splice` the node to the front
(O(1), no invalidation), return the value. `put`: if present, update and splice; else `emplace_front`, record the iterator, and if over capacity erase `back()` from
both. It works because list iterators stay valid through `splice` and through erasure of other nodes.
</details>

<details><summary><b>Q30.</b> What's a strict weak ordering? What if a comparator uses `<=`?</summary>

Irreflexive (`!(a<a)`), asymmetric, transitive, and with transitive equivalence. `<=` breaks irreflexivity. `std::sort`, `std::set` and `std::map` then have
undefined behaviour: in practice out-of-bounds reads in `sort`, corrupted trees, or infinite loops.
</details>

<details><summary><b>Q31.</b> Explain the erase-remove idiom.</summary>

`remove_if` shifts the elements to keep to the front and returns the new logical end. It can't shrink the container because it only has iterators.
`erase(new_end, end())` then destroys the tail. Together they're O(n), versus O(n²) for repeated single erases. C++20 has `std::erase_if(container, pred)`.
</details>

<details><summary><b>Q32.</b> How is a lambda implemented? What does `[=]` capture inside a member function?</summary>

As an unnamed class with the captures as data members and a `const operator()`. `[=]` in a member function captures **the `this` pointer**
(deprecated implicitly in C++20), not copies of the members, so the lambda dangles if the object dies. Use `[*this]` or explicit init-captures.
</details>

### Templates (C4)

<details><summary><b>Q33.</b> What's a forwarding reference?</summary>

A parameter of the exact form `T&&` where `T` is deduced in that call (or `auto&&`). Via reference collapsing, it binds lvalues (`T = U&`, parameter `U&`)
and rvalues (`T = U`, parameter `U&&`). `std::forward<T>(x)` restores the original value category. `std::vector<T>&&` or `T&&` in a
member of an already-instantiated class template is an ordinary rvalue reference.
</details>

<details><summary><b>Q34.</b> Implement `std::move` and `std::forward`.</summary>

```cpp
template <class T> constexpr std::remove_reference_t<T> &&move(T &&t) noexcept {
    return static_cast<std::remove_reference_t<T> &&>(t);
}
template <class T> constexpr T &&forward(std::remove_reference_t<T> &t) noexcept {
    return static_cast<T &&>(t);
}
```
`forward` takes `remove_reference_t<T>&` precisely so `T` **can't** be deduced: the caller must supply it, since `T` carries the lost category.
</details>

<details><summary><b>Q35.</b> What's SFINAE? Where does it apply?</summary>

A failure while substituting template arguments into a function template's **declaration** (return type, parameter types, template parameter
defaults, `noexcept` specification) removes that candidate from overload resolution instead of raising an error. Errors inside the **body** are hard
errors. Tools: `enable_if`, expression SFINAE with `decltype`, the `void_t` detection idiom. Concepts supersede most of it.
</details>

<details><summary><b>Q36.</b> Why must templates usually be defined in headers?</summary>

Instantiation needs the definition at the point of use, and each TU compiles independently. A template body in one `.cpp` can't be instantiated
for types used in another TU, which gives undefined references. Exceptions: explicit instantiation (`template class Foo<int>;`) in the `.cpp` for a known set of types, and modules.
</details>

<details><summary><b>Q37.</b> How does `std::function` work, and when does it allocate?</summary>

Type erasure: a constructor template stores the callable (in a small internal buffer if it fits and is nothrow-movable, else on the heap) and records
type-specific operations (invoke, copy, destroy) in a table or through a virtual base. Calls go through that indirection. It allocates when the callable doesn't qualify for the
buffer: too big, or with a move that may throw. libstdc++ is stricter still: its buffer is 16 bytes and it stores locally only
*trivially copyable* callables, so a lambda capturing a `std::string` always allocates there.
</details>

<details><summary><b>Q38.</b> How does `std::optional<T>` avoid default-constructing `T`?</summary>

It stores raw aligned storage (a union with a dummy member, in practice) plus a `bool`. `emplace` uses placement new and sets the flag after the constructor succeeds.
`reset` calls `~T()` explicitly. Assignment handles four cases (empty/engaged on each side). The special members are conditionally trivial, so
`optional<int>` is trivially copyable.
</details>

<details><summary><b>Q39.</b> What's CRTP good for?</summary>

Static polymorphism. `struct D : Base<D>` lets `Base` call `static_cast<D&>(*this).impl()` with no vtable, so calls inline. Uses: mixins
(operators from a single `less`, counters per type), `enable_shared_from_this`, and hot-loop interfaces. The limit: no runtime heterogeneity (`Base<D1>` and
`Base<D2>` are unrelated types). C++23's deducing `this` replaces many uses.
</details>

<details><summary><b>Q40.</b> Concepts vs `enable_if`?</summary>

The same capability (constraining templates) with readable syntax, composition via `&&`/`||`, overload ordering by subsumption (the more constrained
overload wins automatically), short diagnostics at the call site, and the ability to constrain non-template members such as special member functions of a class template.
</details>

### UB, memory, performance (C5)

<details><summary><b>Q41.</b> Why can UB affect code that runs before the bug?</summary>

The optimiser assumes UB never occurs and derives facts from that. A dereference implies non-null, so a later null check is deleted. A loop that would
read out of bounds "must" exit earlier, so exit conditions are simplified. Signed overflow "can't happen", so `x + 1 > x` is `true`. The
standard imposes no requirements on a program that executes UB, including the parts before it.
</details>

<details><summary><b>Q42.</b> What's strict aliasing? How do you read a float's bits?</summary>

Accessing an object through an lvalue of an unrelated type is UB (except `char`, `unsigned char`, `std::byte`, and signed/unsigned variants). The compiler
uses it to assume that differently-typed pointers don't overlap. Read the bits with `std::memcpy(&u, &f, sizeof u)` or C++20 `std::bit_cast<uint32_t>(f)`. Both compile
to a single move. A pointer cast or a union read is UB in C++.
</details>

<details><summary><b>Q43.</b> Why avoid heap allocation in a packet fast path?</summary>

Latency (tens of nanoseconds or more, plus variance), lock contention in the allocator across cores, fragmentation over long uptimes, cache misses on fresh
memory, and failure modes you can't handle mid-packet. Use preallocated pools, ring buffers, arenas, fixed-capacity containers and object reuse.
</details>

<details><summary><b>Q44.</b> What is false sharing?</summary>

Independent variables written by different threads that sit in the same cache line. Each write invalidates the line in the other cores' caches, so it ping-pongs
and throughput collapses despite no logical sharing. Fix it by aligning or padding per-thread data to 64 bytes (`alignas(64)`, or
`std::hardware_destructive_interference_size`), or by using thread-local accumulation.
</details>

<details><summary><b>Q45.</b> Exceptions: what's "zero-cost"?</summary>

No runtime cost on the non-throwing path: no checks or registration, because unwinding information lives in side tables. Throwing is expensive
(allocation, table lookup, unwinding each frame, historically a global lock), and binaries are larger. Hence exceptions for rare errors, error codes or `expected` for
frequent ones, and `-fno-exceptions` in latency-critical or embedded code.
</details>

<details><summary><b>Q46.</b> What does `noexcept` change?</summary>

Semantically, an escaping exception calls `std::terminate`. For libraries, containers use move instead of copy (`move_if_noexcept`). For codegen, callers can
omit unwinding landing pads. `noexcept(expr)` is also an operator that queries whether an expression may throw, used to make wrappers conditionally `noexcept`.
</details>

<details><summary><b>Q47.</b> Why must an open-addressing table use tombstones on erase?</summary>

Lookups stop at the first empty slot. Emptying a slot in the middle of a probe chain makes later keys in that chain unreachable. A tombstone
says "keep probing". Tombstones accumulate, so count them toward the load factor and clear them on rehash. (Backward-shift deletion in linear probing avoids them.)
</details>

<details><summary><b>Q48.</b> How do you find why a program is slow?</summary>

Reproduce it with a realistic workload and a release build with symbols. `perf stat` for the big picture (IPC, cache misses, branch misses, context
switches). `perf record -g` for hot functions. Then hypothesise (allocation? locks? cache? syscalls?), confirm with a targeted tool (heaptrack,
off-CPU analysis, cachegrind), change one thing, and measure again with enough repetitions to beat the noise.
</details>

### Concurrency (Lesson 03)

<details><summary><b>Q49.</b> Mutex vs spinlock vs atomic?</summary>

A mutex blocks and sleeps in the kernel under contention (futex). It's good for longer or unpredictable critical sections. A spinlock busy-waits: good only for very
short sections with low contention, and never on a single core or with preemption while holding it. An atomic gives lock-free single-word
operations (counters, flags, CAS loops). Composite invariants still need a lock.
</details>

<details><summary><b>Q50.</b> Why must condition variable waits use a predicate loop?</summary>

Spurious wakeups, and stolen wakeups (another thread consumes the item between notify and wake). `cv.wait(lock, [&]{ return !q.empty(); })`
rechecks under the mutex. Also: modify the shared state **while holding the mutex** before notifying, or you get lost wakeups.
</details>

<details><summary><b>Q51.</b> How do deadlocks happen, and how do you prevent them?</summary>

The Coffman conditions: mutual exclusion, hold-and-wait, no preemption, circular wait. The practical fix is a global lock ordering. Also `std::scoped_lock(m1, m2)`
(deadlock-avoiding acquisition), not calling unknown code (callbacks) while holding locks, keeping critical sections small, and `try_lock` with backoff.
</details>

<details><summary><b>Q52.</b> What's a data race vs a race condition?</summary>

A data race: concurrent access to the same memory, at least one write, with no synchronisation. UB in C++, and TSan detects it. A race condition: a logic bug where
the result depends on timing, even with every access synchronised (check-then-act across two locked calls). You can have either without the other.
</details>

<details><summary><b>Q53.</b> What does `std::atomic<int> x; x = x + 1;` do wrong?</summary>

It's a load and a separate store, so two threads can both read 5 and both write 6. Use `x.fetch_add(1)` or `++x`, which are atomic, or a CAS loop for more
complex updates.
</details>

<details><summary><b>Q54.</b> What is the ABA problem?</summary>

In a lock-free CAS on a pointer, a thread reads A, gets preempted, and meanwhile A is popped, freed, and a new node is allocated at the same address A. The
CAS then succeeds on a different logical node, corrupting the structure. Fixes: tagged pointers or counters, hazard pointers, epoch-based reclamation (RCU-like), or not freeing nodes.
</details>

### Modern C++ (C6)

<details><summary><b>Q55.</b> What does `auto operator<=>(const T&) const = default;` give you?</summary>

A memberwise lexicographic three-way comparison, plus an implicitly defaulted `==`. Through rewriting, all six relational operators work. The
return type is the weakest ordering category of the members (`strong_ordering` for ints, `partial_ordering` if any member is a `double`).
</details>

<details><summary><b>Q56.</b> What's `std::span` for?</summary>

A non-owning view over contiguous elements (pointer plus size, with an optional static extent). It replaces `(T* ptr, size_t len)` parameters: it accepts
arrays, `std::array` and `vector` without copies, and keeps size information for bounds-aware code. It dangles like `string_view`.
</details>

<details><summary><b>Q57.</b> Stackless coroutines: what does that mean, and what's the cost?</summary>

Only the coroutine's own frame (locals, parameters, the promise) is saved, usually on the heap, and it can suspend only at its own `co_await`/`co_yield`.
The costs: a frame allocation per coroutine call (elidable when nested lifetimes are provable) and an indirect resume. The traps: reference parameters and a captured
`this` dangling across suspension.
</details>

<details><summary><b>Q58.</b> Why are ranges pipelines lazy, and what's a dangling view?</summary>

Adaptors wrap iterators and compute elements when they're dereferenced, so no intermediate containers are built and infinite ranges (`iota`) work. A view
holds references to its source, so returning a view over a local container dangles. Range algorithms called on an rvalue container return
`std::ranges::dangling` so misuse doesn't compile.
</details>

<details><summary><b>Q59.</b> What would you use instead of exceptions in C++23?</summary>

`std::expected<T, E>`: a return value holding either a value or an error, with monadic `and_then`/`transform`/`or_else`
for chaining. It gives explicit, cheap error paths, suits `-fno-exceptions` code, and is harder to ignore than an error code (and `[[nodiscard]]` on the function helps).
</details>

<details><summary><b>Q60.</b> "What's your favourite modern C++ feature, and why?"</summary>

Pick one you've *used*, and tie it to a bug class or a cost. For example: "`std::span` and `string_view`, because they killed a whole class of
pointer-and-length mismatches in our parsers at zero runtime cost." Or: "Concepts, because constraint errors went from 200 lines to 2."
The interviewer is testing depth and judgement, not trivia.
</details>

---

## 10. Code-reading drills

For each one, say what it prints, or what's wrong and how to fix it. Five minutes each.

**D1**
```cpp
std::vector<int> v{1, 2, 3};
for (auto it = v.begin(); it != v.end(); ++it)
    if (*it == 2) v.push_back(4);
```
<details><summary>Answer</summary>

UB: `push_back` may reallocate (capacity 3 is full), invalidating `it` and `end()`. Fix: iterate by index over the
original size, collect additions and append after the loop, or `reserve` first (still fragile).
</details>

**D2**
```cpp
struct Base { ~Base() { std::puts("~Base"); } };
struct Derived : Base { std::vector<int> data = std::vector<int>(1000); ~Derived() { std::puts("~Derived"); } };
Base *p = new Derived;
delete p;
```
<details><summary>Answer</summary>

UB: a non-virtual destructor. In practice it prints only `~Base`, and `data` leaks 4 KB. Fix: `virtual ~Base() = default;`.
</details>

**D3**
```cpp
std::string_view name() { std::string s = "eth0"; return s; }
int main() { std::printf("%.*s\n", (int)name().size(), name().data()); }
```
<details><summary>Answer</summary>

Dangling: the view points into `s`, which is destroyed at return. It may "work" because of SSO bytes still sitting on the stack, which is the worst kind of bug. Return `std::string`.
</details>

**D4**
```cpp
struct Probe { Probe() { puts("ctor"); } Probe(const Probe&) { puts("copy"); } Probe(Probe&&) noexcept { puts("move"); } };
Probe make() { Probe p; return p; }
Probe make2(bool b) { Probe a, c; return b ? a : c; }
int main() { Probe x = make(); Probe y = make2(true); }
```
<details><summary>Answer</summary>

`make`: `ctor` (NRVO in practice). `make2`: `ctor ctor copy`, because the conditional expression is an lvalue, so neither elision nor implicit move applies. Fix: `if (b) return a; return c;` (each return then moves).
</details>

**D5**
```cpp
int main() {
    std::map<std::string, int> counts;
    if (counts["bgp"] > 0) std::puts("seen");
    std::printf("%zu\n", counts.size());
}
```
<details><summary>Answer</summary>

It prints `1`. `operator[]` inserts a value-initialised `0` for a missing key. Use `find`, `contains` (C++20) or `count` for lookups.
</details>

**D6**
```cpp
std::vector<std::unique_ptr<Job>> jobs;
auto j = std::make_unique<Job>();
jobs.push_back(j);
```
<details><summary>Answer</summary>

It doesn't compile: `unique_ptr` is move-only. Use `jobs.push_back(std::move(j));`, after which `j` is null. Or `jobs.emplace_back(std::make_unique<Job>())`.
</details>

**D7**
```cpp
class Timer {
public:
    void start() { thread_ = std::thread([&] { while (running_) tick(); }); }
    ~Timer() { running_ = false; }
private:
    bool running_ = true;
    std::thread thread_;
    void tick();
};
```
<details><summary>Answer</summary>

Three bugs. (1) `running_` is a plain `bool` shared across threads: a data race. Use `std::atomic<bool>`. (2) The destructor doesn't `join()`,
and destroying a joinable `std::thread` calls `std::terminate`. (3) `start()` called twice move-assigns over a joinable thread, which also terminates.
Fix: set the atomic flag, then `if (thread_.joinable()) thread_.join();` in the destructor. With C++20 `std::jthread` + `stop_token`, declare the jthread
as the **last** member: members are destroyed in reverse order, so it's stopped and joined before the state its loop uses is destroyed.
</details>

**D8**
```cpp
std::uint8_t a = 200, b = 100;
std::uint8_t sum = a + b;
auto sum2 = a + b;
std::printf("%d %d\n", sum, sum2);
```
<details><summary>Answer</summary>

`44 300`. Both operands are promoted to `int`: 300 is truncated to `uint8_t` as 44, while `auto` keeps `int` 300.
</details>

**D9**
```cpp
template <typename T>
void process(T &&arg) {
    store(std::forward<T>(arg));
    log(std::forward<T>(arg));
}
```
<details><summary>Answer</summary>

Forwarding twice. If `arg` is an rvalue, `store` may move from it, and `log` sees a moved-from object. Forward only on the last use: `log(arg); store(std::forward<T>(arg));`.
</details>

**D10**
```cpp
std::unordered_map<int, std::string> m{{1, "a"}};
std::string &ref = m[1];
for (int i = 2; i < 10000; ++i) m[i] = "x";
ref = "changed";
```
<details><summary>Answer</summary>

Valid. A rehash invalidates *iterators* but not references to elements of `unordered_map` (nodes don't move). With a flat hash map
(ex08) or `std::vector`, this would be a use-after-free. Knowing that difference is the point of the drill.
</details>

**D11**
```cpp
struct Packet { std::uint8_t type; std::uint32_t seq; };
void parse(const std::uint8_t *buf) {
    auto *p = reinterpret_cast<const Packet *>(buf);
    handle(p->seq);
}
```
<details><summary>Answer</summary>

Strict aliasing and alignment UB. The wire layout also probably doesn't match the struct: there are 3 padding bytes after `type`, and `seq` needs a byte-order conversion.
Fix: check the length, `memcpy` the fields individually from their wire offsets, then convert with `ntohl`.
</details>

**D12**
```cpp
std::vector<bool> flags(8);
auto &f = flags[0];
f = true;
```
<details><summary>Answer</summary>

It doesn't compile: `vector<bool>::operator[]` returns a proxy *prvalue* (`std::vector<bool>::reference`), which can't bind to `auto&`.
`auto f = flags[0]; f = true;` compiles and does set the bit, through the proxy. Use `std::vector<char>` or `std::bitset` for real elements.
</details>

---

## 11. Design prompts

Twenty minutes each, on a whiteboard or in a blank file. Talk through the interface first, then ownership, threading, failure
handling and complexity. Then write the core.

1. **Thread-safe bounded queue** with `push` (blocking), `try_pop`, `pop_for(timeout)` and `close()`. *Talking points:* one mutex and two condvars, predicate
   waits, what `close` does to blocked waiters, move-only elements, and SPSC lock-free as the fast path when there's exactly one producer and one consumer. (Lesson 03 ex01, ex03.)
2. **Object pool** for `Session` objects: `acquire()` returns a handle that returns itself to the pool on destruction. *Talking points:*
   a `unique_ptr` with a custom deleter as the RAII handle, a free list, thread safety (a per-thread cache plus a global list), what happens when the pool is exhausted,
   and destructor ordering (the pool must outlive its handles).
3. **Logger** used from many threads in a low-latency app. *Talking points:* the hot path does no I/O, no allocation and no locks (write fixed-size
   records into a per-thread SPSC ring buffer, and a background thread formats and writes), `std::source_location`, behaviour when the ring is full (drop and count), and flushing on crash.
4. **Timer wheel** for millions of connection idle timeouts. *Talking points:* `priority_queue` O(log n) vs a hashed wheel O(1),
   cancellation (intrusive list nodes, or lazy deletion with generation counters), tick granularity, and `timerfd` integration with epoll (Lesson 05).
5. **A routing table (LPM)** with concurrent lookups and rare updates. *Talking points:* a trie vs DIR-24-8, read-mostly
   concurrency (RCU / copy-on-write swap of an `atomic<shared_ptr>`), cache footprint per lookup, and update atomicity. (Lesson 05 ex02, the capstone.)
6. **A `small_vector<T, N>`** (inline storage for N elements, heap beyond). *Talking points:* manual lifetime (C4 §10), move semantics
   when inline (elements must be moved one by one: ex03's lesson again), iterator invalidation that differs from `std::vector`, exception safety on growth, and `noexcept` conditions.

**Close with the redo pass:** re-implement `ex02_vector`, `ex03_sso_string`, `ex04_lru_cache` and `ex07_function`
from blank files, in under an hour each, with ASan clean. If you can do that and answer this bank fluently, you're ready.
