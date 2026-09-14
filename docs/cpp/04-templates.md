# C4: Templates and generic programming

**Prepares you for:** `ex05_type_traits`, `ex06_optional`, `ex07_function`.
**Assumes:** [C1](01-foundations.md)–[C3](03-stl.md), [Lesson 02](../lessons/02-cpp-core.md) §5 and §7–8.

Templates are where C++ stops resembling other languages. For interviews you need three
layers: **deduction** (what `T` becomes, and what `auto` and `&&` mean), **compile-time
selection** (specialisation, SFINAE, traits, `if constexpr`, concepts), and **generic
implementation techniques** (manual lifetime, type erasure, CRTP). Library-heavy teams go deep
here. Systems teams mostly ask about the first layer and about costs, so prioritise that way.

**Contents**
1. [Function templates and argument deduction](#1-function-templates-and-argument-deduction)
2. [Class templates, CTAD, dependent names](#2-class-templates-ctad-dependent-names)
3. [auto, decltype, forwarding references, std::forward](#3-auto-decltype-forwarding-references-stdforward)
4. [Specialisation](#4-specialisation) → ex05
5. [Type traits](#5-type-traits) → ex05
6. [SFINAE and enable_if](#6-sfinae-and-enable_if) → ex05
7. [Detection, tag dispatch, `if constexpr`](#7-detection-tag-dispatch-if-constexpr) → ex05
8. [Variadic templates and fold expressions](#8-variadic-templates-and-fold-expressions) → ex05
9. [CRTP and compile-time computation](#9-crtp-and-compile-time-computation) → ex05
10. [Manual lifetime in generic code (how std::optional works)](#10-manual-lifetime-in-generic-code) → ex06
11. [Type erasure (how std::function works)](#11-type-erasure) → ex07
12. [Concepts preview, and the cost of templates](#12-concepts-preview-and-the-cost-of-templates)
13. [Warm-ups](#warm-ups)
14. [Exercise game plans](#exercise-game-plans)
15. [Interview questions](#interview-questions)

---

## 1. Function templates and argument deduction

```cpp
template <typename T>
T max_of(T a, T b) { return a < b ? b : a; }

max_of(3, 7);        // T = int
max_of(3, 7.0);      // ERROR: T deduced as int AND double: conflict
max_of<double>(3, 7.0);   // explicit template argument: no deduction for T
```
A template isn't code. It's a recipe, and each distinct set of template arguments
**instantiates** a separate function. `max_of<int>` and `max_of<double>` are two functions in the binary.

### The three deduction rules (the same rules `auto` follows)

```cpp
template <typename T> void by_value(T x);
template <typename T> void by_ref(T &x);
template <typename T> void by_fwd(T &&x);

int i = 0; const int ci = 0; const int &cr = i; int arr[3];
```
| Call | `by_value` → T | `by_ref` → T | `by_fwd` → T (parameter type) |
|---|---|---|---|
| `(i)` | `int` | `int` | `int&` (`int&`) |
| `(ci)` | `int` (const dropped: it's a copy) | `const int` | `const int&` (`const int&`) |
| `(cr)` | `int` (reference and const dropped) | `const int` | `const int&` |
| `(42)` | `int` | ✗ (can't bind a non-const ref to an rvalue) | `int` (`int&&`) |
| `(arr)` | `int*` (decays) | `int[3]` (no decay: size known) | `int(&)[3]` |

1. **By value:** references, top-level `const` and array/function-ness are stripped. You get a fresh copy.
2. **By reference:** `const` is kept as part of `T`. Arrays don't decay (which is how `tt::array_size` in ex05 works).
3. **`T&&` with deduced `T`** is a **forwarding reference**, not an rvalue reference: an lvalue deduces `T = U&` (§3).

**`auto` uses the same rules**, with one exception: `auto x = {1, 2};` deduces `std::initializer_list<int>`.
```cpp
const std::vector<int> &get();
auto a = get();          // std::vector<int>: a COPY (rule 1)
auto &b = get();         // const std::vector<int>&
auto &&c = get();        // const std::vector<int>&
```

---

## 2. Class templates, CTAD, dependent names

```cpp
template <typename T, std::size_t N = 16>     // type and non-type parameters, defaults
class RingBuffer {
public:
    bool push(const T &v);
    template <typename U> bool push_as(U &&u);  // member template
private:
    std::array<T, N> buf_{};
    std::size_t head_ = 0, tail_ = 0;
};

template <typename T, std::size_t N>
bool RingBuffer<T, N>::push(const T &v) { /* ... */ return true; }   // out-of-class definition

RingBuffer<int, 64> rb;
```

**Class template argument deduction (CTAD, C++17)**
```cpp
std::pair p(1, 2.5);              // std::pair<int, double>
std::vector v{1, 2, 3};           // std::vector<int>
std::lock_guard lk(mutex_);       // std::lock_guard<std::mutex>
template <typename T> struct Wrapper { T value; };
Wrapper(const char *) -> Wrapper<std::string>;   // a deduction guide: "Wrapper w{"x"}" holds std::string
```

**Dependent names: `typename` and `template`**
```cpp
template <typename C>
void print_first(const C &c) {
    typename C::const_iterator it = c.begin();   // C::const_iterator could be a value: `typename` says "type"
    auto x = c.template get<int>();              // `template` says "get is a template, < is not less-than"
}
```
**Two-phase lookup.** Names that don't depend on `T` are looked up where the template is
*defined*. Dependent names are looked up at *instantiation*. The consequence that confuses everyone:
```cpp
template <typename T> struct Base { void helper(); };
template <typename T> struct Derived : Base<T> {
    void run() {
        helper();        // ERROR: not dependent, so not looked up in Base<T> (Base<T> might be specialised)
        this->helper();  // OK: dependent through `this`
    }
};
```

---

## 3. auto, decltype, forwarding references, std::forward

### decltype
```cpp
int x = 0; int &rx = x;
decltype(x)    a;        // int: the declared type of the NAME
decltype((x))  b = x;    // int&: an EXPRESSION that's an lvalue gives T&
decltype(rx)   c = x;    // int&
decltype(x + 1) d;       // int (prvalue)

decltype(auto) get_ref(std::vector<int> &v) { return v[0]; }   // int&: keeps the reference
decltype(auto) oops() { int local = 1; return (local); }       // int& to a local: DANGLING
```

### Forwarding references and reference collapsing
When `T` is deduced, `T&&` accepts **anything**, because of the reference collapsing rules:

| `T` deduced as | `T&&` becomes |
|---|---|
| `U&` (lvalue argument) | `U& &&` → **`U&`** |
| `U` (rvalue argument) | **`U&&`** |

(The rules: `& &`, `& &&` and `&& &` collapse to `&`. Only `&& &&` stays `&&`.)

It's only a forwarding reference when the **exact form `T&&` has `T` deduced in this very call**:
```cpp
template <typename T> void f(T &&x);                // forwarding reference
template <typename T> void g(std::vector<T> &&v);   // rvalue reference to a vector: NOT forwarding
template <typename T> struct S { void h(T &&x); };  // rvalue reference: T was fixed when S<T> was instantiated
auto &&y = expr;                                    // forwarding (range-for uses this)
```

### std::forward: preserve the caller's value category
Inside `f`, `x` has a name, so it's an **lvalue**, whatever was passed. To pass it on as it arrived:
```cpp
template <typename T, typename... Args>
std::unique_ptr<T> make_unique(Args &&...args) {
    return std::unique_ptr<T>(new T(std::forward<Args>(args)...));
}
```
`std::forward<T>(x)` is just a cast: when `T` is `U&` it returns `U&`, and when `T` is `U` it returns `U&&`.
`std::move(x)` always casts to `U&&`.

**When `std::forward` is wrong**
- **Forwarding the same argument twice:** `sink(std::forward<T>(x)); log(std::forward<T>(x));`. The second use may see a moved-from object. Forward only on the last use.
- **On a non-forwarding reference:** for `void g(std::vector<int> &&v)`, use `std::move(v)`.
- **Perfect forwarding fails** for braced init lists (`f({1, 2})` can't deduce), `0` or `NULL` as null pointers (deduced as `int`), bit-fields, and overloaded function names.

---

## 4. Specialisation

```cpp
template <typename T> struct Serializer {                        // primary template
    static std::string to_wire(const T &v) { return v.serialize(); }
};
template <> struct Serializer<bool> {                            // FULL (explicit) specialisation
    static std::string to_wire(bool b) { return b ? "1" : "0"; }
};
template <typename T> struct Serializer<std::vector<T>> {        // PARTIAL specialisation: pattern matching
    static std::string to_wire(const std::vector<T> &v) { /* each element via Serializer<T> */ return {}; }
};
template <typename T> struct Serializer<T *> { /* ... */ };      // matches any pointer type
```
The compiler picks the **most specialised** match. Partial specialisation is the engine of ex05.

**Function templates can't be partially specialised.** Overload them instead. Full specialisations of
function templates are legal but **don't participate in overload resolution** (the primary template
is chosen first, and only then are its specialisations considered), which produces surprising picks. Prefer
overloads, or delegate to a class template.

---

## 5. Type traits

A **trait** is a compile-time function from types to values or types, implemented as a class template:
```cpp
std::is_integral<int>::value        // true.  C++17 shorthand: std::is_integral_v<int>
std::remove_reference<int&>::type   // int.   C++14 shorthand: std::remove_reference_t<int&>
```

| Family | Examples |
|---|---|
| categories | `is_integral`, `is_floating_point`, `is_pointer`, `is_enum`, `is_class`, `is_array` |
| properties | `is_const`, `is_trivially_copyable`, `is_standard_layout`, `is_empty`, `is_polymorphic`, `is_abstract` |
| supported operations | `is_constructible`, `is_copy_constructible`, `is_nothrow_move_constructible`, `is_invocable`, `is_assignable` |
| relationships | `is_same`, `is_base_of`, `is_convertible` |
| transformations | `remove_cv`, `remove_reference`, `decay`, `add_pointer`, `underlying_type`, `common_type`, `invoke_result` |
| utilities | `conditional`, `enable_if`, `void_t`, `integral_constant`, `true_type`, `false_type` |

How they're built (you implement these in ex05):
```cpp
template <typename T> struct is_pointer_raw        : std::false_type {};
template <typename T> struct is_pointer_raw<T *>   : std::true_type  {};     // partial specialisation
template <typename T> struct is_pointer : is_pointer_raw<std::remove_cv_t<T>> {};   // handle int *const

template <typename T> struct remove_const          { using type = T; };
template <typename T> struct remove_const<const T> { using type = T; };
```
Some traits (`is_class`, `is_trivially_copyable`, `is_standard_layout`) **can't** be written in portable
C++. The standard library implements them with compiler intrinsics (`__is_class(T)`).

Where you use traits in real code: `static_assert(std::is_trivially_copyable_v<Header>)` before
`memcpy`, choosing `memmove` over element-wise copy in a container, `noexcept(std::is_nothrow_move_constructible_v<T>)`
conditions (ex06), and constraining templates (§6, §12).

---

## 6. SFINAE and enable_if

**S**ubstitution **F**ailure **I**s **N**ot **A**n **E**rror: if substituting deduced types into a
function template's *signature* (return type, parameter types, template parameters) produces invalid
code, that template is **silently removed** from the overload set. Errors in the *body* are hard errors.

```cpp
template <typename T>
auto size_of(const T &c) -> decltype(c.size()) { return c.size(); }   // removed for types without .size()
std::size_t size_of(...) { return 0; }                                  // C varargs: the worst match, a fallback
```

**`enable_if`** is a controlled substitution failure:
```cpp
template <bool B, typename T = void> struct enable_if {};                // no `type` when false
template <typename T> struct enable_if<true, T> { using type = T; };

// Preferred placement: a defaulted non-type template parameter
template <typename T, std::enable_if_t<std::is_integral_v<T>, int> = 0>
T gcd(T a, T b);
template <typename T, std::enable_if_t<std::is_floating_point_v<T>, int> = 0>
T gcd(T a, T b) = delete;
```
Why that placement? `template <typename T, typename = enable_if_t<A>>` and
`template <typename T, typename = enable_if_t<B>>` are the **same** template (default arguments don't make a
signature), so the second is a redefinition error. The `enable_if_t<..., int> = 0` form differs in the parameter's *type*, so it works.

**Constraining a converting constructor** is the classic real-world use (ex07):
```cpp
template <typename F, typename = std::enable_if_t<!std::is_same_v<std::decay_t<F>, Function>>>
Function(F &&f);
// Without it, copying a NON-const Function lvalue picks this template (F = Function&
// is a better match than const Function&), and tries to store a Function inside a Function.
```

---

## 7. Detection, tag dispatch, `if constexpr`

**The detection idiom** with `void_t` asks "is this expression valid for T?":
```cpp
template <typename...> using void_t = void;

template <typename T, typename = void>
struct has_size : std::false_type {};
template <typename T>
struct has_size<T, void_t<decltype(std::declval<T &>().size())>> : std::true_type {};
```
How it works: `has_size<X>` means `has_size<X, void>`. The partial specialisation matches only if
`void_t<...>` successfully becomes `void`. If `.size()` is invalid, substitution fails and the primary
template (false) wins. `std::declval<T&>()` pretends to produce a `T&` inside unevaluated contexts
(`decltype`, `sizeof`, `noexcept`). Calling it for real is a compile error.

**Tag dispatch** selects an overload with an argument type:
```cpp
template <typename It>
void advance_impl(It &it, long n, std::random_access_iterator_tag) { it += n; }
template <typename It>
void advance_impl(It &it, long n, std::input_iterator_tag) { while (n--) ++it; }
template <typename It>
void my_advance(It &it, long n) {
    advance_impl(it, n, typename std::iterator_traits<It>::iterator_category{});
}
```
(Bidirectional and forward tags *derive* from the input tag, so they convert to it.)

**`if constexpr` (C++17)** replaces most of both inside function bodies:
```cpp
template <typename T>
std::string to_text(const T &v) {
    if constexpr (std::is_arithmetic_v<T>) return std::to_string(v);
    else if constexpr (has_size<T>::value) return "size=" + std::to_string(v.size());
    else return "?";
}
```
The branch not taken is **not instantiated**, so `v.size()` doesn't need to compile for `int`.
A plain `if` would instantiate both branches and fail. ex07 needs exactly this: a runtime
`if` instantiated placement new of a large lambda into a small buffer and produced a warning (it would have been UB if it ever ran).

---

## 8. Variadic templates and fold expressions

```cpp
template <typename... Ts>            // template parameter pack
void log_all(const Ts &...args) {    // function parameter pack
    std::size_t n = sizeof...(args); // number of elements
    (std::cout << ... << args);      // fold expression (C++17): expands to ((cout << a1) << a2) << a3
}

// Pack expansion patterns: the "..." applies to the whole pattern before it
f(std::forward<Args>(args)...);     // f(forward<A1>(a1), forward<A2>(a2), ...)
std::tuple<std::vector<Ts>...> t;   // tuple<vector<A1>, vector<A2>, ...>
g(h(args)...);                      // g(h(a1), h(a2), ...)
g(h(args...));                      // g(h(a1, a2, ...))
```

**Four fold forms**
```cpp
(args + ...)          // unary right fold:  a1 + (a2 + a3)     (empty pack: error, except for && || ,)
(... + args)          // unary left fold:   (a1 + a2) + a3
(args + ... + 0)      // binary right fold: a1 + (a2 + (a3 + 0))   ← works for an empty pack
(0 + ... + args)      // binary left fold
```

**Recursion on type packs** (pre-C++17 style, and still needed for type-level computation):
```cpp
template <typename T, typename... Ts> struct contains : std::false_type {};
template <typename T, typename U, typename... Ts>
struct contains<T, U, Ts...>
    : std::conditional_t<std::is_same_v<T, U>, std::true_type, contains<T, Ts...>> {};
```
`std::variant`, `std::tuple` and `std::visit` are built entirely from this machinery.

---

## 9. CRTP and compile-time computation

**CRTP (Curiously Recurring Template Pattern):** the base takes the derived class as a template argument.
```cpp
template <typename Derived>
struct Counter {
    static inline int created = 0;                 // one counter PER Derived type
    Counter() { ++created; }
};
struct Session : Counter<Session> {};
struct Flow : Counter<Flow> {};

template <typename Derived>
class Shape {                                      // static polymorphism: no vptr, calls inline
public:
    double area() const { return self().area_impl(); }
private:
    const Derived &self() const { return static_cast<const Derived &>(*this); }
};
struct Square : Shape<Square> { double s; double area_impl() const { return s * s; } };
```
Uses: mixins that add operators (ex05 `Comparable`), per-type counters, `std::enable_shared_from_this<T>`,
and static interfaces in hot loops. The limitation: no runtime heterogeneity, so you can't have a
`vector<Shape*>` of mixed types. (C++23's "deducing this" replaces most CRTP.)

**Compile-time computation**
```cpp
constexpr std::uint32_t crc32_table_entry(std::uint32_t i) {   // constexpr function: runs at compile time when needed
    for (int k = 0; k < 8; ++k) i = (i & 1) ? (0xEDB88320u ^ (i >> 1)) : (i >> 1);
    return i;
}
constexpr auto make_table() {
    std::array<std::uint32_t, 256> t{};
    for (std::uint32_t i = 0; i < 256; ++i) t[i] = crc32_table_entry(i);
    return t;
}
static constexpr auto kCrcTable = make_table();                // zero runtime init: lives in .rodata
static_assert(kCrcTable[1] == 0x77073096u);                    // checked by the compiler
```
C++17 `constexpr` functions allow loops, local variables and `std::array`. C++20 adds `constexpr`
`std::vector`/`std::string` (transient allocation), `constexpr` virtual functions, and `constinit`.
A `constexpr` *function* only *may* run at compile time: called with runtime arguments, it runs at
runtime. A `constexpr` *variable* or a `static_assert` forces compile-time evaluation, and `constinit`
(C++20) forces a static variable's *initialisation* to happen at compile time.

---

## 10. Manual lifetime in generic code

Generic containers must separate **allocating memory** from **constructing objects**. Lesson 02
§8 introduced placement new for `Vector`. `Optional<T>` (ex06) is the purest example:

```cpp
template <typename T>
class Optional {
    alignas(T) unsigned char storage_[sizeof(T)];   // bytes, not a T: no T constructor runs
    bool engaged_ = false;

    T *ptr() { return static_cast<T *>(static_cast<void *>(storage_)); }
public:
    template <typename... Args>
    T &emplace(Args &&...args) {
        reset();
        ::new (static_cast<void *>(storage_)) T(std::forward<Args>(args)...);   // may throw...
        engaged_ = true;                                                         // ...so set this AFTER
        return *ptr();
    }
    void reset() noexcept {
        if (engaged_) { ptr()->~T(); engaged_ = false; }   // explicit destructor call
    }
    ~Optional() { reset(); }
};
```

**Why not `T value_; bool engaged_;`?** That would construct a `T` even when empty: impossible if `T`
has no default constructor, and wrong if its constructor has side effects. Alternatives: a `union { T value_; }`
with manual construction (what libstdc++ does, and it's `constexpr`-friendly), or the deprecated `std::aligned_storage_t`.

**The four-way assignment matrix** (ex06 tests every cell):

| this ↓ / other → | empty | engaged |
|---|---|---|
| empty | nothing | **construct** from other's value |
| engaged | **destroy** ours | **assign** `T` to `T` (not destroy + construct) |

**Conditionally trivial special members.** `std::optional<int>` is trivially copyable and trivially destructible, so it can be
`memcpy`'d and passed in registers. Your `Optional` has a user-provided destructor, so it's never trivial. The fix:
- C++17: layers of base classes, selected by `std::is_trivially_destructible_v<T>` and friends (that's a big part of why libstdc++'s `<optional>` runs to well over a thousand lines).
- C++20: several overloads distinguished by `requires`:
  ```cpp
  ~Optional() requires std::is_trivially_destructible_v<T> = default;
  ~Optional() { reset(); }
  ```

**Language-lawyer corner:** after placement new into `storage_`, accessing the object through a pointer
derived from `storage_` technically needs `std::launder` in some cases (for example, when `T` has const or reference
members and the storage is reused). Mention that it exists.

---

## 11. Type erasure

**The problem:** store "any callable with signature `int(int)`" in one type, where each lambda has a
unique, unnamed type.

**The technique:** a constructor *template* sees the concrete type once, and captures what it needs
into a table of function pointers:
```cpp
template <typename R, typename... Args>
class Function<R(Args...)> {
    struct VTable {
        R    (*invoke)(void *obj, Args &&...args);
        void (*copy)(const void *src, void *dst);
        void (*relocate)(void *src, void *dst) noexcept;
        void (*destroy)(void *obj) noexcept;
    };

    template <typename F>                          // one static table per stored type F
    static inline const VTable kTableFor = {
        [](void *o, Args &&...a) -> R { return std::invoke(*static_cast<F *>(o), std::forward<Args>(a)...); },
        [](const void *s, void *d) { ::new (d) F(*static_cast<const F *>(s)); },
        [](void *s, void *d) noexcept { ::new (d) F(std::move(*static_cast<F *>(s))); static_cast<F *>(s)->~F(); },
        [](void *o) noexcept { static_cast<F *>(o)->~F(); },
    };

    std::aligned_storage_t<3 * sizeof(void *)> buf_;   // small buffer
    const VTable *vt_ = nullptr;
public:
    template <typename F /* constrained, §6 */>
    Function(F &&f) { /* place F in buf_ (or a F* to the heap); vt_ = &kTableFor<std::decay_t<F>>; */ }
    R operator()(Args... a) const { return vt_->invoke(&buf_, std::forward<Args>(a)...); }
};
```
(Captureless lambdas convert to function pointers, which makes the table above legal.)

The same pattern with inheritance:
```cpp
struct Concept { virtual ~Concept() = default; virtual R call(Args...) = 0; virtual Concept *clone() const = 0; };
template <typename F> struct Model : Concept { F f; R call(Args... a) override { return f(a...); } /* ... */ };
std::unique_ptr<Concept> self_;   // always heap-allocated, and an extra hop through the object's vptr
```

**Small buffer optimisation rules** (why ex07 has three conditions):
- `sizeof(F) <= buffer`: it fits;
- `alignof(F) <= alignof(max_align_t)`: it's aligned;
- `std::is_nothrow_move_constructible_v<F>`: moving a `Function` must be `noexcept`, and moving an inline `F` calls `F`'s move constructor.

**Where type erasure appears:** `std::function`, `std::any`, `std::shared_ptr`'s deleter (so
`shared_ptr<T>` has the same type whatever the deleter), `std::pmr::memory_resource`, `std::move_only_function`
(C++23: allows move-only callables like a lambda capturing a `unique_ptr`), and `function_ref` (non-owning, never allocates: ideal for callback parameters).

**Costs to state:** an indirect call that's not inlinable, possible heap allocation, and the SBO buffer inflating
`sizeof`. Prefer a template parameter when the callable doesn't need to be stored.

---

## 12. Concepts preview, and the cost of templates

C++20 **concepts** replace most SFINAE with readable constraints and readable errors (C6 has more):
```cpp
template <typename T>
concept Hashable = requires(const T &a) {
    { std::hash<T>{}(a) } -> std::convertible_to<std::size_t>;
};

template <Hashable K, typename V> class FlatHashMap { /* ... */ };
void index(Hashable auto const &key);      // abbreviated function template
template <typename T> requires std::integral<T> T gcd(T a, T b);
```

**What templates cost** (the interview question "what are the downsides of templates?"):
- **Compile time:** every TU that uses `vector<Foo>` instantiates it again, and the linker discards duplicates. Mitigations: `extern template class std::vector<Foo>;` in headers plus one explicit instantiation in a `.cpp`, fewer includes, precompiled headers, C++20 modules.
- **Binary size:** one copy of the code per distinct argument set. Mitigation: hoist type-independent code into a non-template base (the "thin template" idiom), e.g. one `void*`-based implementation behind a typed template facade.
- **Error messages:** walls of text. Concepts help a lot.
- **Implementation visibility:** the code lives in headers.
- **Upside:** zero-overhead abstraction. `std::sort` with a lambda is inlined into specialised machine code.

---

## Warm-ups

- **W1. Deduction table.** Reproduce the table in §1. For each cell, print the deduced type with a helper: `template <typename T> void show(T &&) { std::puts(__PRETTY_FUNCTION__); }`.
- **W2. Forwarding.** Write `template <typename... Args> Probe make_probe(Args &&...args)` and show that `make_probe(p)` copies while `make_probe(Probe{})` moves. Break it by removing `std::forward`, and explain the output.
- **W3. Specialise.** A `template <typename T> std::string type_name()` that returns "int", "double", "pointer to X" (recursively) and "vector of X", using class template specialisation underneath.
- **W4. SFINAE vs `if constexpr`.** Write `to_text(v)` three ways: two `enable_if` overloads, tag dispatch, and `if constexpr`. Then make one version fail by using a plain `if`.
- **W5. constexpr table.** Build the CRC32 table from §9 at compile time. Prove it with `static_assert`, and check with `nm` or `objdump -s` that it lives in `.rodata`.
- **W6. Tiny `any`.** Implement `class Any` holding any copyable type with `Any::get<T>()` that throws on a type mismatch. Use either the virtual `Concept/Model` form or a function-pointer table. Compare `sizeof`.

<details><summary>W2 key insight</summary>

Inside `make_probe`, `args` are named, so they're lvalues. Without `std::forward<Args>(args)...` the
`Probe` constructor always receives an lvalue and **copies**, even when the caller passed a temporary.
With `forward`, `Args` is `Probe&` for the lvalue call (a copy) and `Probe` for the temporary (a move).
</details>

<details><summary>W6 sketch (virtual form)</summary>

```cpp
class Any {
    struct Base { virtual ~Base() = default; virtual std::unique_ptr<Base> clone() const = 0;
                  virtual const std::type_info &type() const = 0; };
    template <typename T> struct Holder : Base {
        T value;
        explicit Holder(T v) : value(std::move(v)) {}
        std::unique_ptr<Base> clone() const override { return std::make_unique<Holder>(value); }
        const std::type_info &type() const override { return typeid(T); }
    };
    std::unique_ptr<Base> p_;
public:
    template <typename T, typename = std::enable_if_t<!std::is_same_v<std::decay_t<T>, Any>>>
    Any(T &&v) : p_(std::make_unique<Holder<std::decay_t<T>>>(std::forward<T>(v))) {}
    Any(const Any &o) : p_(o.p_ ? o.p_->clone() : nullptr) {}
    Any &operator=(Any o) noexcept { p_ = std::move(o.p_); return *this; }
    template <typename T> T &get() {
        if (!p_ || p_->type() != typeid(T)) throw std::bad_cast();
        return static_cast<Holder<T> &>(*p_).value;
    }
};
```
</details>

---

## Exercise game plans

### ex05_type_traits (≈90 min)
1. Work top to bottom. Every stub compiles but gives the wrong answer, so run `make test EX=type_traits T=<name>` per section.
2. `is_same`, `remove_*`: one partial specialisation each. `remove_cvref` composes them (reference first).
3. `is_pointer`: a helper on `T*`, applied after `remove_cv_t`.
4. `enable_if`: the primary template must be **empty**. The test checks that `type` doesn't exist.
5. `array_size`: take `T (&)[N]` and return `N`. The rejection test only passes when pointers don't match.
6. `has_size`: add the second `typename = void` parameter and the `void_t` specialisation. `PrivateSize` should be false, because access checking happens during substitution.
7. `size_or_minus_one`: two overloads with `enable_if_t<has_size_v<C>, int> = 0` and its negation.
8. `contains` / `index_of`: recursion on the pack, as in §8. `sum` and `all_true`: binary folds with an identity element.
9. `Comparable`: implement the six hidden friends in terms of `self().less(...)`.

### ex06_optional (≈90 min)
1. `construct` and `reset` first: they're the only places that create or destroy the `T`.
2. The value constructors and `emplace` call `construct`.
3. The copy and move constructors check `other.engaged_`.
4. Copy and move assignment: write the four-case `if/else if/else`. Run `T=copy_assign_four_cases`, which counts every special member call.
5. `value()` throws `std::bad_optional_access`. `value_or` returns by value.
6. `swap`: three cases.
7. `make MODE=asan test EX=ex06_optional`: leaks mean a missing `reset()`; double destruction means `engaged_` wasn't cleared.

### ex07_function (≈2 h)
1. Read §11 and the header comment. Draw the buffer for a small lambda and for a large one.
2. `stored_inline<D>()`: three conditions.
3. `InlineOps<D>` and `HeapOps<D>`: four static functions each. For heap storage the buffer holds a `D*`.
4. `make_vtable<D>()`: `if constexpr (stored_inline<D>())` returns one table or the other.
5. The converting constructor: add the `enable_if` constraint (the test `type_properties` checks it), then the `if constexpr` placement.
6. Copy, move, assign and `reset`. Moving leaves the source empty.
7. `operator()`: throw `std::bad_function_call` when empty. `static_cast<R>(...)` handles `R = void`.
8. Stretch: add `target_type()` via `typeid` in the vtable, and a `move_only_function` variant that drops `copy`.

---

## Interview questions

1. How does template argument deduction work for `T`, `T&` and `T&&` parameters? What happens to const and arrays?
2. What does `auto` deduce for `auto x = expr` when `expr` returns `const std::vector<int>&`?
3. What is a forwarding reference? How is it different from an rvalue reference? What is reference collapsing?
4. Implement `std::move` and `std::forward`. Why does `forward` need an explicit template argument?
5. When is using `std::forward` a bug?
6. `decltype(x)` vs `decltype((x))`? When is `decltype(auto)` dangerous?
7. Why do you need `typename` in `typename T::value_type`? When do you need `this->`?
8. Full vs partial specialisation. Why can't function templates be partially specialised, and what do you do instead?
9. What is SFINAE? Where does substitution failure count, and where is it a hard error?
10. Implement `enable_if`. Why is `typename = enable_if_t<...>` a problem for overloads?
11. Implement `is_same`, `remove_const` and `is_pointer`. Which traits can't be implemented in pure C++?
12. Explain the detection idiom with `void_t`.
13. What does `if constexpr` do that a regular `if` can't?
14. What are fold expressions? Write `sum(args...)` that works with zero arguments.
15. What is CRTP? Give two uses, and its limitation compared with virtual functions.
16. How does `std::optional` store its value without a heap allocation or a default-constructed `T`?
17. What's the exception-safety issue when constructing the value inside `optional::emplace`?
18. How does `std::function` work? What's the small buffer optimisation, and when does it allocate?
19. Why must the converting constructor of `std::function` be constrained?
20. What are the costs of templates, and how do you reduce compile time and binary size?

**Now start coding:** `make test EX=ex05_type_traits`.
