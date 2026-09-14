# C1: Foundations, the language itself

**Prepares you for:** `ex01_text`, `ex02_rational`, and [Lesson 02](../lessons/02-cpp-core.md).
**Assumes:** you've programmed before (any language) and have seen C or C++ at some point.

Interviewers rarely ask "what is a pointer". They hand you 15 lines and ask what prints, what's
wrong, or what it costs. Every one of those questions rests on this lesson: how code becomes a
binary, how integers convert, what a reference really is, what `const` promises, and when
objects are born and die. Get these solid and the advanced material is just combinations of them.

**Contents**
1. [From source to binary: preprocess, compile, link](#1-from-source-to-binary)
2. [Fundamental types and conversions](#2-fundamental-types-and-conversions)
3. [Initialisation](#3-initialisation)
4. [Control flow and everyday modern syntax](#4-control-flow-and-everyday-modern-syntax)
5. [Pointers and references](#5-pointers-and-references)
6. [const correctness](#6-const-correctness)
7. [Functions: passing, returning, overloading](#7-functions-passing-returning-overloading) → ex01
8. [Strings, string_view, vector, optional](#8-strings-string_view-vector-optional) → ex01
9. [Scope, lifetime, storage duration, linkage](#9-scope-lifetime-storage-duration-linkage)
10. [User-defined types: struct, class, enum class](#10-user-defined-types) → ex02
11. [Operator overloading essentials](#11-operator-overloading-essentials) → ex02
12. [Exceptions: the basics](#12-exceptions-the-basics) → ex02
13. [Warm-ups](#warm-ups)
14. [Exercise game plans](#exercise-game-plans)
15. [Interview questions](#interview-questions)

---

## 1. From source to binary

```
 a.cpp ──preprocess──▶ translation unit ──compile──▶ a.o ─┐
 b.cpp ──preprocess──▶ translation unit ──compile──▶ b.o ─┼──link──▶ program
                                     libstdc++.so, libc ─┘
```

- **Preprocessor.** `#include` pastes a file's text in, `#define` does text substitution,
  and `#if` removes text. The result is one **translation unit** (TU) per `.cpp`. See it with `g++ -E a.cpp`.
- **Compiler.** Turns one TU into an object file of machine code, plus a symbol table of
  what it defines and what it needs. It knows nothing about other TUs.
- **Linker.** Matches every "needed" symbol with exactly one definition.

That model explains the two linker errors you'll see forever:

```cpp
// util.hpp
int square(int x);          // DECLARATION: "this exists somewhere"
// util.cpp
int square(int x) { return x * x; }   // DEFINITION: the actual code
// main.cpp
#include "util.hpp"
int main() { return square(3); }
```
- Forget to compile/link `util.cpp`: **`undefined reference to square(int)`**.
- Put the *definition* in the header and include it from two `.cpp` files: **`multiple definition of square(int)`**.
  Fix: keep definitions in `.cpp` files, or mark the function `inline`. `inline` means
  "identical definitions in multiple TUs are allowed; the linker keeps one". (It barely affects inlining any more.)

**The One Definition Rule (ODR).** Every function and variable is *defined* once in the program,
except `inline` things, templates and class definitions, which may appear in many TUs but must be
**token-for-token identical**. Violating that is undefined behaviour, and nobody is required to diagnose it.

**Header hygiene**
```cpp
#pragma once                 // or classic include guards: #ifndef UTIL_HPP / #define / #endif
#include <string>            // include what YOU use; don't rely on transitive includes
namespace util {             // never `using namespace` in a header: it leaks into every includer
std::string trim(const std::string &s);
}
```

**Name mangling.** C++ encodes parameter types into symbol names (`_ZN4util4trimERKSs`), because
overloads need distinct symbols. `extern "C"` turns it off, so C code can call you. `nm -C a.o` demangles.

**Templates must (usually) live in headers.** The compiler needs the template *body* at the point
where `vector<Packet>` is used, to generate that code. A body in a `.cpp` is invisible to other TUs.

### Check yourself
<details><summary>1. Why does `#include`-ing a header with `int counter = 0;` into two .cpp files fail to link?</summary>

That's a variable *definition* in each TU, so there are two definitions of `counter`. Use
`extern int counter;` in the header and `int counter = 0;` in one `.cpp`, or C++17
`inline int counter = 0;` in the header.
</details>
<details><summary>2. Does the compiler see util.cpp when compiling main.cpp?</summary>

No. Each TU compiles alone. main.cpp only sees the declaration from the header, and the
linker connects the call later. That's why link-time optimisation (`-flto`) exists: it lets the
optimiser inline across TUs.
</details>

---

## 2. Fundamental types and conversions

| Type | Typical size (x86-64 Linux) | Notes |
|---|---|---|
| `bool` | 1 | `true`/`false`; converts to 1/0 |
| `char` | 1 | **signedness is implementation-defined** (signed on x86, unsigned on ARM Linux) |
| `short`, `int` | 2, 4 | `int` is at least 16 bits by the standard |
| `long` | 8 | **4 on Windows** (LLP64). Use `<cstdint>` when size matters |
| `long long` | 8 | at least 64 bits |
| `float`, `double` | 4, 8 | IEEE-754 in practice |
| `std::size_t` | 8 | unsigned; the result type of `sizeof`, and container sizes |
| `T*` | 8 | |

Use `std::uint8_t`, `std::int32_t`, `std::uint64_t` (from `<cstdint>`) for wire formats,
registers and anything with a fixed layout. Use `int` for ordinary arithmetic, and `std::size_t` for sizes and indexes.

### The conversion rules that cause real bugs

**Integer promotion.** Operands smaller than `int` (`char`, `short`, `uint8_t`) are promoted to `int` before arithmetic.
```cpp
std::uint8_t a = 200, b = 100;
auto c = a + b;            // int, 300, not 44
std::uint8_t d = ~a;       // ~ promotes to int: ~200 = -201, truncated to 55. OK here, but:
if (~a == 55) {}           // FALSE: compares int -201 with 55
```

**Usual arithmetic conversions.** Mixed signed/unsigned of the same rank goes to **unsigned**.
```cpp
int i = -1;
unsigned u = 1;
if (i < u) {}              // FALSE: -1 converts to 4294967295
std::vector<int> v;
if (-1 < v.size()) {}      // FALSE, same reason (compilers warn: -Wsign-compare)
```

**The `size_t` countdown loop.**
```cpp
for (std::size_t i = v.size() - 1; i >= 0; --i)  // i >= 0 is ALWAYS true: infinite loop,
                                                 // and v.size()-1 wraps if v is empty
for (std::size_t i = v.size(); i-- > 0;)         // correct idiom
```

**Overflow.**
- *Unsigned* arithmetic wraps modulo 2ⁿ. That's defined behaviour.
- *Signed* overflow is **undefined behaviour**. The optimiser assumes it never happens, so
  `if (x + 1 < x)` can be deleted entirely. Check *before* the operation: `if (x > INT_MAX - 1)`.

**Narrowing.** `int n = 3.9;` silently gives 3. `double → float`, `long → int` and `int → char` all truncate silently, unless you use brace init (§3).

**Floating point.** `0.1 + 0.2 != 0.3`. Compare with a tolerance. Never use a `float` as a loop counter or for money.

**Casts.** Prefer the named casts, because they say what you mean and are greppable:
- `static_cast<T>(x)`: ordinary conversions (int↔double, enum↔int, base↔derived pointer when you *know*).
- `const_cast<T>(x)`: remove `const`. Writing through it to a truly const object is UB.
- `reinterpret_cast<T>(x)`: pointer↔integer, unrelated pointer types. Rarely legal to dereference (C5 covers strict aliasing).
- `dynamic_cast<T>(x)`: checked downcast in polymorphic hierarchies (C2).
- C-style `(T)x`: tries all of the above in turn. Avoid it: it will silently do a `reinterpret_cast`.

---

## 3. Initialisation

C++ has several initialisation syntaxes, and they differ in ways interviewers poke at.

```cpp
int a;            // DEFAULT-initialised: for a local int, an INDETERMINATE value. Reading it is UB.
int b = 0;        // copy-initialisation
int c(0);         // direct-initialisation
int d{0};         // direct-list-initialisation ("brace init")
int e{};          // VALUE-initialised: 0
int f = {};       // 0

static int g;     // statics and globals are zero-initialised: 0

double x = 3.7;
int n1 = x;       // 3, silently
int n2{x};        // ERROR: narrowing conversion inside braces
```

**Prefer braces** for locals: `{}` forbids narrowing, and `T x{}` always gives a well-defined
zero or default. Two exceptions:

```cpp
std::vector<int> v1(3, 7);   // 3 elements: {7, 7, 7}
std::vector<int> v2{3, 7};   // 2 elements: {3, 7}. Braces prefer the initializer_list constructor!

struct Timer {};
Timer t();                   // "most vexing parse": declares a FUNCTION t returning Timer
Timer t2{};                  // an object
```

**`auto`** deduces from the initialiser:
```cpp
auto i = 42;          // int
auto s = "hi";        // const char*   (not std::string!)
auto str = std::string("hi");
const auto &r = v1;   // const std::vector<int>&  (auto alone DROPS references and top-level const)
auto copy = r;        // std::vector<int>: a copy!
```

**`const` and `constexpr`**
```cpp
const int limit = read_config();  // runtime constant: can't change after init
constexpr int kMtu = 1500;        // compile-time constant: usable as an array size, a case label, a template argument
constexpr int sq(int x) { return x * x; }
std::array<int, sq(4)> table;     // evaluated at compile time
```

---

## 4. Control flow and everyday modern syntax

```cpp
std::vector<std::string> names{"eth0", "eth1"};

for (const auto &n : names) {}          // range-for: const& avoids a copy per element
for (auto &n : names) n += "/0";        // & to modify in place
for (auto n : names) {}                 // COPIES each string: usually a mistake

std::map<std::string, int> ports{{"ssh", 22}, {"bgp", 179}};
for (const auto &[name, port] : ports) {}   // structured bindings (C++17)

if (auto it = ports.find("ssh"); it != ports.end()) {   // if-with-initialiser: `it` scoped to the if
    std::printf("%d\n", it->second);
}

switch (proto) {
case 6:  handle_tcp(); break;
case 17: handle_udp(); [[fallthrough]];  // intentional fall-through: say so, and the warning goes away
default: count_other();
}

auto [it, inserted] = ports.emplace("http", 80);   // bind a pair (or tuple, or aggregate) to names
```

**Short-circuiting**: `p && p->ok()` is safe because `&&` evaluates left to right and stops early.

**Order of evaluation is mostly unspecified**: in `f(g(), h())`, `g` and `h` may run in either order.
`i = i++ + 1` was UB before C++17. Don't write code whose meaning depends on it.

---

## 5. Pointers and references

```cpp
int x = 10;
int *p = &x;        // p holds the ADDRESS of x
*p = 20;            // dereference: x is now 20
int *q = nullptr;   // a pointer to nothing. Use nullptr, never NULL or 0
int &r = x;         // r IS x: another name for the same object
r = 30;             // x is now 30
```

| | Pointer `T*` | Reference `T&` |
|---|---|---|
| Can be null | yes | no (a "null reference" only exists after UB) |
| Can be reseated | yes (`p = &y`) | no: `r = y` *assigns y's value to x* |
| Must be initialised | no | yes |
| Arithmetic | yes (`p + 1`) | no |
| Typical use | optional/nullable, arrays, ownership in C APIs | parameters, return of an existing object |

**A reference is not an object.** You can't have a pointer to a reference, an array of
references or (directly) a `vector<T&>`. Under the hood it's usually implemented as a pointer, but
its *semantics* are "alias".

### Dangling: the bug class you must recognise instantly

```cpp
int &bad1() { int local = 5; return local; }                // local dies at return
const char *bad2() { std::string s = "x"; return s.c_str(); } // s's buffer freed at return
std::string_view bad3() { return std::string("tmp"); }      // view into a destroyed temporary

std::vector<int> v{1, 2, 3};
int &first = v[0];
v.push_back(4);    // may REALLOCATE: `first` now refers to freed memory
first = 9;         // UB (ASan: heap-use-after-free)
```

**`const T&` binds to temporaries and extends their lifetime**, but only for a *local* reference bound directly:
```cpp
const std::string &s = std::string("hi");   // OK: temporary lives as long as s
struct Holder { const std::string &ref; };
Holder h{std::string("hi")};                // DANGLES: no extension through a member
```

### Arrays and pointers
```cpp
int arr[4] = {1, 2, 3, 4};
int *p = arr;            // arrays DECAY to a pointer to the first element
sizeof(arr);             // 16: the whole array
sizeof(p);               // 8: just a pointer
void f(int a[]);         // actually `void f(int *a)`. The size is lost, which is why C APIs pass (ptr, len)
p[2] == *(p + 2);        // true, by definition
```
In C++ prefer `std::array<int, 4>` (no decay, knows its size) or `std::vector<int>`, and pass
`std::span<int>` (C++20) or (pointer, size) where you need a view.

---

## 6. const correctness

Read declarations **right to left**:
```cpp
const int *a;         // pointer to const int: can't change *a, can change a
int const *b;         // same thing
int *const c = &x;    // const pointer to int: can change *c, can't change c
const int *const d = &x;  // neither
```

**const member functions** promise not to modify the object (they get a `const T* this`):
```cpp
class Port {
public:
    int speed() const { return speed_; }      // callable on const Port
    void set_speed(int s) { speed_ = s; }     // not callable on const Port
private:
    int speed_ = 0;
    mutable std::mutex m_;                    // mutable: may change even in const methods (caches, locks)
};

void print(const Port &p) {
    p.speed();       // OK
    p.set_speed(1);  // ERROR
}
```

Why it matters:
- A `const&` parameter is a promise to the caller, and it lets callers pass temporaries.
- const-correctness is **viral in a good way**. Once one function takes `const Port&`, everything it calls on the port must be `const`. Add `const` from the start.
- You can overload on const: `T &operator[](size_t)` and `const T &operator[](size_t) const`.
- **Top-level const on by-value parameters** (`void f(const int x)`) is invisible to callers. It's fine in definitions and noise in declarations.

---

## 7. Functions: passing, returning, overloading

### How to pass parameters (the rules most codebases follow)

| You want to... | Parameter type | Example |
|---|---|---|
| read a cheap value (≤ 2 words, trivially copyable) | `T` | `int`, `double`, `std::string_view`, iterators, small structs |
| read an expensive object | `const T&` | `const std::vector<Route>&` |
| read text | `std::string_view` | accepts `std::string`, `"literal"`, `char` buffers, without allocating |
| modify the caller's object | `T&` | `void normalise(Route &r)` |
| **take ownership / keep a copy** ("sink") | `T` by value, then `std::move` it into place | `void set_name(std::string n) { name_ = std::move(n); }` |
| optionally take an object | `T*` (nullable) or `std::optional<T>` | |

The sink rule is subtle and asked a lot. Taking `std::string n` **by value** means:
an lvalue argument makes one copy (unavoidable, you need your own), and an rvalue argument makes
**zero** copies (it's moved in, then moved again into the member). One function handles both efficiently.

### Returning

**Return by value.** Don't return `std::vector` by pointer or out-parameter "for speed":
```cpp
std::vector<Route> load_routes() {
    std::vector<Route> out;
    // ...fill...
    return out;   // NRVO: constructed directly in the caller's storage, or at worst moved. Never copied.
}
```
Never `return std::move(local);`: it *disables* NRVO (C2 §5 has the details).

Return `std::optional<T>` for "maybe a value", and a `T&` only to something that outlives the call (a member, an element of a parameter).

### Overloading

Same name, different parameter lists. The compiler picks the best match, roughly: exact match >
promotion (`char`→`int`, `float`→`double`) > standard conversion (`int`→`double`) > user-defined
conversion (constructor, conversion operator). An ambiguous best match is a compile error.
```cpp
void log(int);
void log(double);
void log(const std::string &);
log(42);       // int
log(3.0f);     // double (promotion)
log("hi");     // std::string (user-defined conversion from const char*)
log(42L);      // ERROR: ambiguous, long→int and long→double are both conversions
```
Return type doesn't participate. Default arguments go in the **declaration**, once.

---

## 8. Strings, string_view, vector, optional

### std::string: an owning, growable, contiguous, null-terminated buffer
```cpp
std::string s = "eth0";
s += "/1";                 // may reallocate
s.size();                  // 6 (not counting the '\0')
s.c_str();                 // const char* for C APIs, valid until s is modified or destroyed
s.substr(0, 3);            // "eth": a NEW string (allocates, unless short: SSO, C2 & ex03)
s.find('/');               // index, or std::string::npos
std::to_string(42);        // "42"
std::stoi("42");           // 42; throws on garbage. Prefer std::from_chars (no locale, no throw)
```

### std::string_view: a non-owning (pointer, length) window
```cpp
bool starts_with_eth(std::string_view name) {   // accepts std::string, "literal", char[] without copying
    return name.substr(0, 3) == "eth";         // substr on a view is O(1): just a smaller window
}
```
**Rules:** pass `string_view` by value. **Never store one** unless you control the lifetime of
what it points at. It isn't necessarily null-terminated, so don't pass `sv.data()` to a C function expecting a C string.

### std::vector: the default container
```cpp
std::vector<int> v;
v.reserve(1000);          // one allocation up front if you know the size
v.push_back(1);           // amortised O(1)
v.emplace_back(2);        // construct in place (matters for non-trivial types)
v[0];                     // unchecked
v.at(0);                  // checked: throws std::out_of_range
v.back(); v.pop_back();
v.erase(v.begin() + i);   // O(n): shifts everything after i
```
Use it unless you have a measured reason not to. Lesson C3 explains why.

### std::optional
```cpp
std::optional<int> parse_port(std::string_view s);
if (auto p = parse_port(arg)) use(*p);         // contextually converts to bool
int port = parse_port(arg).value_or(8080);
```
Better than: sentinel values (`-1` is sometimes a valid value), out-parameters plus a `bool`, or throwing for an expected failure.

### `<cctype>` trap (tested in ex01)
```cpp
char c = '\xE9';               // é in Latin-1; negative where char is signed
std::isspace(c);               // UB: argument must be representable as unsigned char, or EOF
std::isspace(static_cast<unsigned char>(c));   // correct
```

---

## 9. Scope, lifetime, storage duration, linkage

**Storage duration.** When is the object created and destroyed?

| Duration | Declared as | Lifetime |
|---|---|---|
| automatic | local variable | block entry → block exit (reverse order of construction) |
| static | global, `static` local, `static` member | program start (or first use for locals) → program exit |
| thread | `thread_local` | thread start/first use → thread exit |
| dynamic | `new` / `make_unique` | until `delete` / owner releases |

```cpp
Logger &logger() {
    static Logger instance;   // constructed on first call; C++11 guarantees thread-safe init
    return instance;          // "Meyers singleton"
}
```
**Static initialisation order fiasco.** Globals in *different* TUs are initialised in unspecified order. A
global whose constructor uses another TU's global may see it uninitialised. The function-local static above is the standard fix.

**Linkage.** Can a name be seen from other TUs?
```cpp
int shared_counter;              // external linkage: visible to the linker
static int file_counter;         // internal linkage: private to this TU (C style)
namespace { int also_private; }  // internal linkage: the C++ style, works for types too
const int kLimit = 10;           // namespace-scope const: internal linkage by default in C++
inline constexpr int kMax = 64;  // C++17: one shared definition across TUs, safe in headers
```

**Namespaces**
```cpp
namespace net::ipv4 { struct Addr {}; }   // nested (C++17 syntax)
using net::ipv4::Addr;                     // bring one name in: fine in .cpp files
using namespace std;                       // everything: never in headers, debatable in .cpp files
```

---

## 10. User-defined types

```cpp
struct Point { int x = 0; int y = 0; };   // struct: members PUBLIC by default. Use for plain data
Point p{3, 4};                            // aggregate initialisation
Point q = {.x = 1, .y = 2};               // designated initialisers (C++20)

class Interface {                         // class: members PRIVATE by default. Use when there's an invariant
public:
    explicit Interface(std::string name, int mtu = 1500)
        : name_(std::move(name)), mtu_(mtu)   // member initialiser list: in DECLARATION order
    {
        if (mtu_ < 68) throw std::invalid_argument("mtu too small");
    }
    const std::string &name() const { return name_; }
    int mtu() const { return mtu_; }
private:
    std::string name_;
    int mtu_;
};
```
- **The only difference** between `struct` and `class` is default access (members and base classes).
- **Invariant:** a condition that's always true of a valid object (`mtu_ >= 68`). Constructors establish it, and private data plus public member functions preserve it. That's the actual purpose of `private`.
- **Initialise members in the initialiser list**, not by assignment in the body. Members are already constructed before the body runs, and `const` members and references *must* be initialised in the list.
- **Members initialise in declaration order**, whatever order you write the list in. `-Wreorder` warns about it.
- **`explicit`** on single-argument constructors stops surprise implicit conversions: with it, `void bring_up(const Interface &);` called as `bring_up(std::string("eth0"))` won't compile. Make it the default, and drop it only when implicit conversion is the point (as for `Rational` from `int` in ex02).

```cpp
enum Color { Red, Green };            // unscoped: names leak into the enclosing scope, converts to int
enum class Proto : std::uint8_t {     // scoped: Proto::Tcp, no implicit int conversion, explicit size
    Tcp = 6, Udp = 17
};
auto raw = static_cast<std::uint8_t>(Proto::Tcp);
```
Always use `enum class` for new code.

---

## 11. Operator overloading essentials

Lesson 02 §6 covers the syntax. Here's the design side, which ex02 tests.

**Canonical forms**
```cpp
class Money {
public:
    Money &operator+=(const Money &o) { cents_ += o.cents_; return *this; }  // member, returns *this by ref
    friend Money operator+(Money a, const Money &b) { return a += b; }      // non-member, lhs by value
    friend bool operator==(const Money &a, const Money &b) { return a.cents_ == b.cents_; }
    friend bool operator<(const Money &a, const Money &b) { return a.cents_ < b.cents_; }
    friend std::ostream &operator<<(std::ostream &os, const Money &m) { return os << m.cents_; }
private:
    long cents_ = 0;
};
```

**Why is the binary `+` a non-member?** With a member `Money::operator+(const Money&)`, the
expression `m + 5` works (5 converts through an implicit constructor) but `5 + m` doesn't compile:
implicit conversions are never applied to the object a member function is called on. A
non-member treats both sides symmetrically. A `friend` defined inside the class (a "hidden
friend") is only found by argument-dependent lookup, which keeps overload sets small.

**Rules of thumb**
- `=`, `[]`, `()`, `->` and conversion operators must be members.
- Compound assignment (`+=`) is a member. Binary arithmetic and comparisons are non-members.
- `<<` / `>>` for streams are non-members (the left operand is the stream).
- Keep semantics unsurprising: `+` shouldn't modify its operands, and `==` must be an equivalence relation.
- Don't overload `&&`, `||` or `,`: you lose short-circuiting and sequencing.
- Pre-C++20 you write `==` and `<`, then derive `!=`, `>`, `<=` and `>=` from them. C++20 `<=>` generates them (C6).

---

## 12. Exceptions: the basics

```cpp
#include <stdexcept>

int parse_mtu(std::string_view s) {
    auto v = parse_int(s);
    if (!v) throw std::invalid_argument("mtu: not a number");
    if (*v < 68) throw std::out_of_range("mtu: too small");
    return *v;
}

try {
    int mtu = parse_mtu(arg);
} catch (const std::out_of_range &e) {    // catch by CONST REFERENCE: no slicing, no copy
    std::fprintf(stderr, "%s\n", e.what());
} catch (const std::exception &e) {       // more general handlers AFTER specific ones
    // ...
}
```

- `throw` unwinds the stack: every fully constructed local in each exited scope is destroyed. This is why RAII (Lesson 02 §3) makes cleanup automatic.
- **When to throw:** a constructor that can't establish its invariant (there's no other way to fail a constructor), or a real *exceptional* failure the immediate caller can't handle. **Not** for expected outcomes like "key not found" or "user typed garbage in an input field". Use `optional` or an error code there.
- **Never let an exception escape a destructor.** Destructors are implicitly `noexcept`, so escaping calls `std::terminate`.
- Many embedded and low-latency codebases compile with `-fno-exceptions`. Know both styles; C5 §5 compares them.
- Deeper material (guarantees, `noexcept`, copy-and-swap) is in Lesson 02 §9.

---

## Warm-ups

- **W1. Build model.** Create `math.hpp` (declaration), `math.cpp` (definition) and `main.cpp`. Compile with `g++ -c` separately, then link. Reproduce both "undefined reference" and "multiple definition", then fix each. Run `nm -C math.o`.
- **W2. Predict the output**, then run:
  ```cpp
  unsigned u = 0; int i = -1;
  std::printf("%d\n", i < u);
  std::uint8_t a = 255; std::printf("%d\n", a + 1);
  char c = 200; std::printf("%d\n", c);
  std::printf("%zu\n", sizeof(long));
  std::vector<int> v(2, 5), w{2, 5}; std::printf("%zu %zu\n", v.size(), w.size());
  ```
- **W3. Dangling detector.** Write three dangling bugs from §5 (local reference, `c_str` of a local, reference into a vector across `push_back`). Build with `-fsanitize=address` and read each report.
- **W4. `Temperature` class.** Stores kelvin as a `double` with the invariant `>= 0`. Constructor throws on violation, and has `static Temperature from_celsius(double)`, `celsius() const`, `+=`, non-member `+`, `==`, `<` and `operator<<`. Show that `t + 5.0` and `5.0 + t` both work, and argue whether they *should*.
- **W5. Word count.** Read stdin, and print the 10 most common words with counts. Use `std::string`, `std::unordered_map<std::string, int>`, `std::vector<std::pair<...>>` and `std::sort` with a lambda.

<details><summary>W2 answers</summary>

`0` (-1 becomes UINT_MAX), `256` (promoted to int), `-56` on x86 Linux (char is signed; implementation-defined), `8`, `2 2`
(`v(2, 5)` is two fives; `w{2, 5}` is the elements 2 and 5).
</details>

<details><summary>W5 solution</summary>

```cpp
#include <algorithm>
#include <cstdio>
#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>

int main() {
    std::unordered_map<std::string, int> freq;
    std::string word;
    while (std::cin >> word) ++freq[word];                 // operator[] value-initialises to 0

    std::vector<std::pair<std::string, int>> items(freq.begin(), freq.end());
    auto top = std::min<std::size_t>(10, items.size());
    std::partial_sort(items.begin(), items.begin() + top, items.end(),
                      [](const auto &a, const auto &b) {
                          return a.second != b.second ? a.second > b.second : a.first < b.first;
                      });
    for (std::size_t i = 0; i < top; ++i)
        std::printf("%6d %s\n", items[i].second, items[i].first.c_str());
}
```
`partial_sort` is O(n log k) instead of O(n log n). Mentioning that unprompted is a good interview signal.
</details>

---

## Exercise game plans

### ex01_text (≈90 min)
1. Read `text.hpp` top to bottom. Note which functions return **views into their input**.
2. `trim`: two indices, then `substr`. Remember the `unsigned char` cast.
3. `split`: loop on `find(delim, start)`. The last field is everything after the last delimiter, and it may be empty. `split("")` is one empty field.
4. `join`: sum the sizes first, `reserve`, then append.
5. `parse_int`: the hardest one. Handle the sign, then require at least one digit. For overflow, accumulate **negatively** (`value = value * 10 - d`) and check `value < (INT_MIN + d) / 10` *before* multiplying. Then `INT_MIN` falls out naturally, and only the positive case needs the `value == INT_MIN` rejection.
6. `reverse_words`: compact in place with a read and a write index, then reverse the whole string, then reverse each word. Draw it on paper first.
7. `make MODE=asan test EX=ex01_text` must pass: the high-byte test exists to catch the `isspace` UB.

### ex02_rational (≈60 min)
1. Constructor first: zero check, sign fix, `std::gcd`. Everything else builds on the invariant.
2. `+=` via the formula, constructing a new `Rational` to normalise. `-=` is `+= -rhs`.
3. Non-member `+ - * /` are one-liners on top of the compound operators.
4. `/=` must throw **before** modifying `*this` (there's a test for it).
5. `<`: cross-multiply. The denominators are positive by the invariant, so no sign flip is needed.
6. Ask yourself: why does `1 + r` compile? Remove the non-member `operator+`, make it a member, and read the error.

---

## Interview questions

1. Walk through what happens between `g++ main.cpp util.cpp` and a running binary. What does the linker do?
2. What is the One Definition Rule? What does `inline` mean today?
3. Why must template definitions usually be in headers?
4. What's the difference between a declaration and a definition? Give an example of each for a function, a variable and a class.
5. What is `-1 < 0u`, and why? What's integer promotion?
6. Is signed integer overflow defined? Unsigned? What can the optimiser do with that?
7. Pointer vs reference: list four differences. When do you use each?
8. What is a dangling reference? Show three ways to create one.
9. Explain `const int *`, `int *const` and a `const` member function. What is `mutable` for?
10. How should you pass a `std::string` you only read? One you'll store? Why is by-value right for the second?
11. What is `std::string_view`? When is it dangerous?
12. `std::vector<int> v{3, 7}` vs `std::vector<int> v(3, 7)`?
13. What are the storage durations? When is a function-local `static` initialised, and is it thread-safe?
14. What's the static initialisation order fiasco, and how do you avoid it?
15. `struct` vs `class`? When do you use which?
16. Why do members initialise in declaration order, and what bug can that cause?
17. Why is `operator+` usually a non-member, while `operator+=` is a member?
18. When should a constructor be `explicit`?
19. Why catch exceptions by `const&`?
20. `enum` vs `enum class`?

**Now start coding:** `make test EX=ex01_text`.
