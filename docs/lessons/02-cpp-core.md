# Lesson 02: Modern C++ for systems programmers

**Prepares you for:** `modules/02-cpp-core` (UniquePtr → Vector → SharedPtr). Lesson 03 also relies on sections 11–12.
**JD lines:** *"Strong proficiency in C and C++ systems programming … memory optimization"*

C++ interviews for embedded and networking roles are about **ownership and lifetime**: who
owns this memory, when is it freed, what happens on copy, move and exceptions, and what it
costs. You're expected to explain RAII, the rule of 5, move semantics and smart pointers,
and to spot the bug in a class that manages a resource.

**Contents**
1. [C → C++: what changes](#1-c--c-what-changes)
2. [Classes](#2-classes)
3. [Object lifetime and RAII](#3-object-lifetime-and-raii)
4. [Copying: shallow vs deep, rule of 3](#4-copying-shallow-vs-deep-rule-of-3)
5. [Moving: value categories, rvalue references, rule of 5](#5-moving-value-categories-rvalue-references-rule-of-5)
6. [Operator overloading](#6-operator-overloading)
7. [Templates](#7-templates)
8. [Raw storage and placement new](#8-raw-storage-and-placement-new) → ex02
9. [Exceptions and exception safety](#9-exceptions-and-exception-safety) → ex02
10. [Smart pointers](#10-smart-pointers) → ex01, ex03
11. [std::atomic in 10 minutes](#11-stdatomic-in-10-minutes) → ex03
12. [STL survival kit: containers, lambdas, optional, function](#12-stl-survival-kit)
13. [Exercise game plans](#13-exercise-game-plans)
14. [Interview questions](#14-interview-questions)

---

## 1. C → C++: what changes

```cpp
#include <cstdio>     // C headers become <cXXX> (still usable: std::printf or printf)
#include <cstdint>    // std::uint32_t, also available as uint32_t
#include <string>
#include <vector>

namespace net {                       // namespaces prevent name collisions
    int mtu = 1500;
}

int main() {
    auto n = net::mtu;                // auto: type deduced (int)
    bool up = true;                   // real bool type
    int *p = nullptr;                 // nullptr, not NULL
    std::string name = "eth0";        // owns its memory, grows itself
    std::vector<int> ports{22, 179};  // dynamic array
    for (int port : ports)            // range-based for
        std::printf("%d\n", port);
    for (auto &port : ports)          // by reference: can modify in place
        port += 1;
}
```

- **Overloading:** two functions may share a name if their parameter types differ.
- `new`/`delete` replace `malloc`/`free` for objects (they also run constructors and destructors).
- A `struct` can have member functions. Everything from C still works.
- `static_cast<uint8_t>(x)` is the explicit, searchable cast. Avoid C-style `(uint8_t)x` in C++.

### References: aliases, not pointers
```cpp
int x = 1;
int &r = x;          // r is another name for x. Must be initialised; can't be null; can't be re-bound.
r = 5;               // x == 5

void by_value(std::string s);           // copies the argument
void by_ref(std::string &s);            // can modify the caller's object
void by_cref(const std::string &s);     // no copy, read-only: the default for non-trivial types
```
Rule of thumb: pass cheap types (`int`, pointers) **by value**, big ones **by `const &`**, and use `&` only when you intend to modify.

---

## 2. Classes

```cpp
class Interface {
public:
    Interface() = default;                                  // compiler-generated default ctor
    explicit Interface(std::string name, int mtu = 1500)    // default argument
        : name_(std::move(name)), mtu_(mtu) {}              // member initializer list

    const std::string &name() const { return name_; }       // const member fn: can't modify *this
    int mtu() const { return mtu_; }
    void set_mtu(int m) { mtu_ = m; }

    static int count;                                       // one per class, not per object

private:
    std::string name_;                                      // trailing _ marks members (common style)
    int mtu_ = 1500;                                        // default member initializer
};
int Interface::count = 0;                                   // static member definition
```

**Why the initializer list?** Members are constructed **before** the constructor body runs.
Assigning in the body means default-constructing first and then assigning (wasteful). For
references, `const` members and types without default constructors, the body is too late.
Members are initialised in **declaration order**, not in the order you list them.

**Why `explicit`?** A one-argument constructor is also an implicit conversion:
```cpp
struct Ptr { Ptr(int *p); };        // not explicit
void f(Ptr p);
int x; f(&x);                        // compiles silently: builds a Ptr from int*. For an owning
                                     // pointer that means "takes ownership of a stack variable" → crash
```
Make every single-argument constructor `explicit` unless you want the conversion. ex01 has a test for this.

**`const` member functions** can be called on `const` objects. Mark every function that doesn't modify state as `const`.

### Inheritance and virtual functions (runtime polymorphism)
```cpp
class Port {                                   // abstract base: an interface
public:
    virtual ~Port() = default;                 // VIRTUAL destructor: required if you delete via Port*
    virtual int send(const uint8_t *buf, size_t n) = 0;   // pure virtual: derived classes must implement
    virtual const char *kind() const { return "generic"; }
};

class EthernetPort : public Port {
public:
    int send(const uint8_t *buf, size_t n) override { /* ... */ return (int)n; }  // override: compiler checks it
    const char *kind() const override { return "ethernet"; }
};

std::unique_ptr<Port> p = std::make_unique<EthernetPort>();
p->send(data, len);        // calls EthernetPort::send through the vtable
```
```
 EthernetPort object          vtable for EthernetPort
 ┌──────────┐                 ┌────────────────────────────┐
 │ vptr ────┼───────────────► │ ~EthernetPort              │
 │ members  │                 │ EthernetPort::send         │
 └──────────┘                 │ EthernetPort::kind         │
                              └────────────────────────────┘
```
- Every object with virtual functions carries a hidden **vptr** (8 bytes). Each virtual call is an indirect call, which can't be inlined and may mispredict. That's why hot packet paths avoid virtual calls and use templates instead ("static polymorphism").
- **Without a virtual destructor**, `delete p` through a `Port*` runs only `~Port`. The derived part never gets destroyed (undefined behaviour, and usually a leak).
- In C, the same idea is a struct of function pointers (`struct file_operations` in the Linux kernel).

---

## 3. Object lifetime and RAII

### Construction and destruction order
```cpp
struct Noisy {
    const char *n;
    explicit Noisy(const char *name) : n(name) { std::printf("+%s ", n); }
    ~Noisy() { std::printf("-%s ", n); }
};

void f() {
    Noisy a("a");
    Noisy b("b");
    {
        Noisy c("c");
    }                     // -c
    Noisy *h = new Noisy("heap");
    delete h;             // -heap
}                         // -b -a    ← reverse order of construction
// prints: +a +b +c -c +heap -heap -b -a
```
- Automatic (stack) objects die at the closing `}` of their scope, **in reverse order**, including when an exception passes through (stack unwinding).
- Heap objects die when you `delete` them. Forget, and it's a leak.
- Members are destroyed after the destructor body runs, in reverse declaration order.

### RAII = Resource Acquisition Is Initialization
Put every resource (memory, file descriptor, lock, socket) inside an object whose destructor releases it.

```cpp
#include <unistd.h>
#include <fcntl.h>

class Fd {
public:
    explicit Fd(int fd) : fd_(fd) {}
    ~Fd() { if (fd_ >= 0) ::close(fd_); }
    int get() const { return fd_; }
    Fd(const Fd &) = delete;              // copying would close twice (see §4)
    Fd &operator=(const Fd &) = delete;
private:
    int fd_;
};

int read_config() {
    Fd f(::open("/etc/hostname", O_RDONLY));
    if (f.get() < 0) return -1;
    char buf[64];
    if (::read(f.get(), buf, sizeof buf) <= 0)
        return -1;                        // fd closed automatically
    return 0;                             // fd closed automatically
}
```
Compare that with the C version, where every early `return` needs its own `close()`. Missing one is exactly the leak in debugging-lab bug04.

The standard library is full of RAII: `std::vector`/`std::string` (memory), `std::unique_ptr` (any heap object), `std::lock_guard` (a mutex), `std::fstream` (a file), `std::thread` (must be joined).

---

## 4. Copying: shallow vs deep, rule of 3

### The problem
```cpp
class Buffer {
public:
    explicit Buffer(size_t n) : data_(new char[n]), size_(n) {}
    ~Buffer() { delete[] data_; }
private:
    char *data_;
    size_t size_;
};

void oops() {
    Buffer a(100);
    Buffer b = a;     // compiler-generated copy: copies the POINTER (shallow)
}                     // ~b deletes data_, then ~a deletes the SAME pointer → double free
```
```
after `Buffer b = a;`
   a.data_ ──┐
             ├──►  [100 bytes]      two owners, one allocation
   b.data_ ──┘
```

### The fix: define what copying means
```cpp
class Buffer {
public:
    explicit Buffer(size_t n) : data_(new char[n]), size_(n) {}
    ~Buffer() { delete[] data_; }

    Buffer(const Buffer &o)                     // copy constructor: build a NEW object from o
        : data_(new char[o.size_]), size_(o.size_) {
        std::memcpy(data_, o.data_, size_);     // deep copy
    }

    Buffer &operator=(const Buffer &o) {        // copy assignment: overwrite an EXISTING object
        if (this == &o) return *this;           // self-assignment: a = a
        char *fresh = new char[o.size_];        // allocate first: if new throws, *this is untouched
        std::memcpy(fresh, o.data_, o.size_);
        delete[] data_;
        data_ = fresh;
        size_ = o.size_;
        return *this;                           // return *this so a = b = c works
    }
private:
    char *data_;
    size_t size_;
};
```
**Copy constructor vs copy assignment:**
```cpp
Buffer b = a;     // copy CONSTRUCTOR (b is being created). The '=' here is not assignment!
Buffer c(a);      // copy constructor
c = a;            // copy ASSIGNMENT (c already exists)
```

**Rule of 3:** if a class needs a custom destructor, copy constructor or copy assignment, it needs all three.

**Or forbid copying:** `= delete`. That's right for unique resources (a file descriptor, a socket, `UniquePtr`, a mutex).

---

## 5. Moving: value categories, rvalue references, rule of 5

### Why move?
```cpp
std::vector<std::string> make_names();   // returns a vector of 1 million strings
std::vector<std::string> v = make_names();
```
Deep-copying 1 million strings out of a temporary that is about to be destroyed anyway is
absurd. **Moving** steals the temporary's internals (a few pointers) and leaves it empty.

### lvalues and rvalues
- **lvalue:** has a name or an address you can take, and outlives the expression. `x`, `v[3]`, `*p`, `obj.member`.
- **rvalue:** a temporary with no name that dies at the end of the full expression. `42`, `a + b`, `std::string("hi")`, `make_names()`.

```cpp
int x = 5;
int &lr = x;            // lvalue reference binds to lvalues
// int &bad = 5;        // error: can't bind a non-const lvalue ref to an rvalue
const int &cr = 5;      // OK: const lvalue ref binds to anything (extends the temporary's lifetime)
int &&rr = 5;           // rvalue reference binds to rvalues
// int &&bad2 = x;      // error: x is an lvalue
int &&ok = std::move(x);// std::move(x) is an rvalue expression
```

### Overload resolution chooses copy or move
```cpp
void take(const std::string &s);   // #1 lvalues (copy)
void take(std::string &&s);        // #2 rvalues (can steal)

std::string name = "eth0";
take(name);                // #1
take(name + "0");          // #2 (temporary)
take(std::move(name));     // #2: "I promise I'm done with name"
```

### `std::move` does not move
It's just `static_cast<T&&>(x)`, a label that says "you may steal from this". The **move constructor or move assignment** that gets selected does the stealing. After a move, the source is in a **valid but unspecified** state: you may destroy it or assign to it, but don't rely on its value.

**Trap:** a named rvalue reference is itself an **lvalue**:
```cpp
void f(std::string &&s) {
    std::string a = s;              // COPIES: s has a name, so it's an lvalue here
    std::string b = std::move(s);   // moves
}
```

### Writing move operations
```cpp
class Buffer {
    char *data_ = nullptr;
    size_t size_ = 0;
public:
    Buffer(Buffer &&o) noexcept                       // move constructor
        : data_(std::exchange(o.data_, nullptr)),     // take the pointer, leave nullptr behind
          size_(std::exchange(o.size_, 0)) {}

    Buffer &operator=(Buffer &&o) noexcept {          // move assignment
        if (this != &o) {                             // self-move guard: a = std::move(a)
            delete[] data_;                           // release what we had
            data_ = std::exchange(o.data_, nullptr);
            size_ = std::exchange(o.size_, 0);
        }
        return *this;
    }
};
```
```
before move:   a.data_ ──► [bytes]        b.data_ = nullptr
after  b = std::move(a):
               a.data_ = nullptr          b.data_ ──► [bytes]      one owner, no copy
```
`std::exchange(obj, new_value)` sets `obj` to `new_value` and returns the **old** value (header `<utility>`).

### Why `noexcept` matters (tested in ex02)
When `std::vector` grows, it must move every element to new storage. If a move threw halfway,
elements would be lost, breaking vector's guarantee. So vector **only moves if the move
constructor is `noexcept`; otherwise it copies** (`std::move_if_noexcept`). Forgetting
`noexcept` silently turns every reallocation into a deep copy.

### The rules
- **Rule of 5:** destructor, copy ctor, copy assign, move ctor, move assign. If you customise one, think about all five.
- **Rule of 0 (preferred):** use members that already manage themselves (`std::vector`, `std::string`, `std::unique_ptr`) and write none of the five. The compiler-generated versions do the right thing.
- Declaring a destructor or copy operation **suppresses** the implicit move operations. Your "move" silently becomes a copy.

### Check yourself
1. `Buffer b = a;` vs `Buffer b = std::move(a);` vs `b = a;`. Which special member runs for each?
2. What state should a moved-from `UniquePtr` be in?
3. You wrote a destructor and a copy constructor for a class, but no move operations. What does `Buffer c = std::move(b);` do?

<details><summary>Answers</summary>

1. Copy constructor; move constructor; copy assignment.
2. Empty (`get() == nullptr`), so its destructor does nothing and it can be reused.
3. It calls the **copy** constructor. A user-declared copy constructor or destructor suppresses the implicit move constructor, and `const Buffer&` binds to the rvalue. It compiles, runs, and is silently slow.
</details>

---

## 6. Operator overloading

You need these for smart pointers and containers:
```cpp
template <typename T>
class Ptr {
    T *p_;
public:
    T &operator*() const noexcept  { return *p_; }             // *ptr
    T *operator->() const noexcept { return p_; }              // ptr->member
    explicit operator bool() const noexcept { return p_ != nullptr; }   // if (ptr)
};

class Vec {
    int *data_;
public:
    int &operator[](size_t i)             { return data_[i]; }  // v[i] = 5   (mutable object)
    const int &operator[](size_t i) const { return data_[i]; }  // x = cv[i]  (const object)
};
```
- `explicit operator bool` lets `if (p)` work but stops `int n = p;` from compiling.
- Assignment operators return `T&` (`*this`) so they can chain.
- Provide both `const` and non-`const` `operator[]`.

---

## 7. Templates

### Function and class templates
```cpp
template <typename T>
T max_of(T a, T b) { return a > b ? a : b; }
max_of(3, 7);            // T deduced = int
max_of<double>(3, 7.5);  // explicit

template <typename T, std::size_t N>          // non-type parameter (ex03 in Lesson 03 uses this)
class FixedStack {
    T items_[N];
    std::size_t n_ = 0;
public:
    bool push(const T &v) { if (n_ == N) return false; items_[n_++] = v; return true; }
};
FixedStack<int, 16> s;

template <typename T, typename Deleter = DefaultDelete<T>>   // default template argument (ex01)
class UniquePtr;
```
- Templates are **instantiated** per type at compile time: `FixedStack<int,16>` and `FixedStack<double,16>` are different classes. There's zero runtime cost, but more code.
- The compiler needs the full definition wherever a template is used, so **templates live in headers** (`.hpp`). That's why Module 02 exercises are header-only.
- Errors are verbose. Read the **first** error line and the "required from here" line.

### Compile-time checks (used in tests)
```cpp
#include <type_traits>
static_assert(sizeof(void *) == 8, "64-bit only");
std::is_copy_constructible<UniquePtr<int>>::value            // false: copy is deleted
std::is_nothrow_move_constructible<UniquePtr<int>>::value    // true: move is noexcept
```

### Variadic templates and perfect forwarding
```cpp
template <typename T, typename... Args>           // Args: zero or more types
T *make(Args &&...args) {                         // Args&& here is a FORWARDING reference
    return new T(std::forward<Args>(args)...);    // '...' expands: forward<A1>(a1), forward<A2>(a2), ...
}
make<std::string>(3, 'x');                        // new std::string(3, 'x') → "xxx"
```
**Why `std::forward`?** Inside `make`, `args` have names, so they're lvalues. `std::forward<Args>(args)` restores each argument's **original** category: an rvalue passed in gets moved, an lvalue gets copied. This is how `make_unique`, `emplace_back` and `std::thread`'s constructor pass arguments through without extra copies.

`T&&` is a forwarding reference **only** when `T` is a deduced template parameter of that function. `std::string&&` is always a plain rvalue reference.

---

## 8. Raw storage and placement new

`new T[n]` allocates **and constructs n objects**. A vector with capacity 1000 and size 3 must
hold exactly 3 live objects, so it separates the steps:

| Step | Code | Runs a constructor/destructor? |
|---|---|---|
| allocate raw bytes | `T *mem = static_cast<T*>(::operator new(n * sizeof(T)));` | no |
| construct at an address | `::new (static_cast<void*>(mem + i)) T(args...);` | constructor |
| destroy in place | `mem[i].~T();` | destructor |
| free raw bytes | `::operator delete(mem);` | no |

```
capacity 6, size 3:
 mem ─► [ T obj ][ T obj ][ T obj ][ raw  ][ raw  ][ raw  ]
         live     live     live     ← never touch as a T until placement-new'd
```

### Growing (reallocation)
```
old: [a][b][c]           (cap 3, full)      push_back(d):
new: [ ][ ][ ][ ][ ][ ]  (cap 6, raw)
1. placement-new a', b', c' in new storage, moving from old (move_if_noexcept)
2. destroy old a, b, c (~T)
3. free old storage
4. placement-new d at new[3]
```
**Invariant to protect:** every constructed object is destroyed exactly once. Every raw slot is never destroyed.

**Aliasing trap:** `v.push_back(v[0])` passes a reference *into the old storage*. If you reallocate first, that reference dangles before you copy it. Fix: construct the new element into a temporary before reallocating, or construct it in the new buffer before destroying the old one.

---

## 9. Exceptions and exception safety

```cpp
#include <stdexcept>
int parse_port(const std::string &s) {
    int v = std::stoi(s);                           // throws std::invalid_argument / out_of_range
    if (v < 0 || v > 65535) throw std::out_of_range("port");
    return v;
}
try {
    parse_port("99999");
} catch (const std::out_of_range &e) {              // catch by const reference
    std::printf("bad: %s\n", e.what());
} catch (...) {                                     // anything else
    throw;                                          // rethrow the current exception
}
```

### Stack unwinding
When an exception propagates, every fully-constructed automatic object between the `throw` and
the `catch` is destroyed. With RAII, nothing leaks. With raw `new`/`delete`, it does.

### The four guarantees
| Guarantee | Meaning | Example |
|---|---|---|
| no-throw | never throws | destructors, `swap`, move ops (`noexcept`) |
| strong | on exception, state is exactly as before (commit-or-rollback) | `vector::push_back` |
| basic | no leaks, object still valid but state unspecified | most operations |
| none | anything can happen | avoid |

### Trap: a throwing constructor doesn't run its destructor
```cpp
class Two {
    int *a_, *b_;
public:
    Two() : a_(new int), b_(new int) {}   // if `new int` for b_ throws, ~Two NEVER runs → a_ leaks
    ~Two() { delete a_; delete b_; }
};
```
The object was never fully constructed, so C++ doesn't destroy it. Only its **fully constructed members** are destroyed. Fixes:
- Make each resource its own RAII member: `std::unique_ptr<int> a_, b_;`.
- Or use a **delegating constructor**: `Vector(const Vector &o) : Vector() { ...body... }`. Once the delegated-to constructor finishes, the object counts as constructed, so a throw in the body *does* run the destructor. ex02 relies on this.

### Copy-and-swap: strong-guarantee assignment in 4 lines
```cpp
class Vec {
public:
    void swap(Vec &o) noexcept { std::swap(data_, o.data_); std::swap(size_, o.size_); std::swap(cap_, o.cap_); }

    Vec &operator=(Vec other) noexcept {   // parameter BY VALUE: the caller copy- or move-constructs it
        swap(other);                       // take other's contents; other gets our old contents
        return *this;
    }                                      // other destroyed here → frees our OLD data
};
```
- If the copy throws, it throws *before* entering `operator=`, so `*this` is untouched (strong guarantee).
- Self-assignment just works.
- One function serves both copy assignment (`a = b`) and move assignment (`a = std::move(b)`).

---

## 10. Smart pointers

| | `std::unique_ptr<T>` | `std::shared_ptr<T>` | `std::weak_ptr<T>` |
|---|---|---|---|
| Ownership | exactly one owner | shared, reference-counted | observes, doesn't own |
| Copy | ❌ (move only) | ✅ (increments count) | ✅ |
| Size | 1 pointer (+ stateful deleter) | 2 pointers | 2 pointers |
| Cost | zero overhead | heap control block, **atomic** inc/dec on copy | same block |
| Create with | `std::make_unique<T>(args)` | `std::make_shared<T>(args)` | from a `shared_ptr` |

```cpp
auto u = std::make_unique<Interface>("eth0");   // unique owner
auto u2 = std::move(u);                          // ownership transferred; u is now null
std::vector<std::unique_ptr<Interface>> v;
v.push_back(std::move(u2));                      // containers of move-only types work

auto s1 = std::make_shared<Interface>("eth1");
auto s2 = s1;                                    // use_count 2
std::weak_ptr<Interface> w = s1;                 // use_count still 2
if (auto locked = w.lock()) { /* object still alive, locked keeps it alive here */ }
```

### shared_ptr internals (ex03 builds this)
```
 SharedPtr a ─┐                     ┌──────────── control block ────────────┐
              ├──► ctrl_ ──────────►│ strong = 2   weak = 1+1   T *ptr ─────┼──► [T object]
 SharedPtr b ─┘                     └───────────────────────────────────────┘
 WeakPtr   w ──────► ctrl_ ────────────────▲
```
- `strong` hits 0: delete the **object**. (The control block stays while weak refs exist.)
- `weak` hits 0: delete the **control block**.
- Convention: the strong owners collectively hold one weak reference, so the block can't vanish while any owner lives.

### Cycles leak with shared_ptr
```
 parent ──shared──► child
 parent ◄──shared── child      counts never reach 0 → both leak
 fix: child holds weak_ptr<parent>
```

### Custom deleters
```cpp
struct FileCloser { void operator()(FILE *f) const { if (f) std::fclose(f); } };
std::unique_ptr<FILE, FileCloser> f(std::fopen("/etc/hostname", "r"));
```

---

## 11. std::atomic in 10 minutes

`count++` on a shared `long` is **three steps**: load, add, store. Two threads can interleave and lose an update:
```
thread A: load 5          add → 6          store 6
thread B:       load 5          add → 6          store 6      → result 6, expected 7
```
`std::atomic` performs the whole operation as one indivisible CPU instruction:
```cpp
#include <atomic>
std::atomic<long> refs{1};
refs.fetch_add(1);             // atomic ++, returns the OLD value
long old = refs.fetch_sub(1);  // atomic --, returns the OLD value
if (old == 1) { /* WE took it from 1 to 0: we're the one who must free */ }
refs.load();                   // read
refs.store(5);                 // write
```
**Compare-and-swap (CAS):** "set it to `desired` only if it still equals `expected`":
```cpp
long expected = refs.load();
while (expected != 0) {
    if (refs.compare_exchange_weak(expected, expected + 1))
        break;            // success: we incremented a nonzero count
    // failure: `expected` was reloaded with the current value; loop and re-check != 0
}
```
That loop is exactly `WeakPtr::lock()`: never resurrect a count that already hit 0. (A plain
`if (refs.load() != 0) refs++` is broken: the count can hit 0 between the check and the increment.)

Lesson 03 covers atomics properly.

---

## 12. STL survival kit

```cpp
#include <vector>
#include <string>
#include <array>
#include <deque>
#include <unordered_map>
#include <optional>
#include <functional>
#include <algorithm>

std::vector<int> v;  v.reserve(100);  v.push_back(1);  v.emplace_back(2);  v.size();  v[0];  v.at(0);
std::array<uint8_t, 6> mac{};                       // fixed size, on the stack, like a C array
std::deque<int> q;   q.push_back(1);  q.pop_front(); // efficient at both ends (queues)
std::unordered_map<std::string, int> ports{{"ssh", 22}};
ports["bgp"] = 179;
if (auto it = ports.find("ssh"); it != ports.end()) std::printf("%d\n", it->second);

std::optional<int> maybe_port(bool ok) { if (ok) return 179; return std::nullopt; }
if (auto p = maybe_port(true)) std::printf("%d\n", *p);   // optional: a value or nothing

std::sort(v.begin(), v.end());
```

### Lambdas: inline function objects
```cpp
int base = 10;
auto add       = [](int a, int b) { return a + b; };       // captures nothing
auto add_base  = [base](int x) { return x + base; };       // captures base BY VALUE (a copy)
auto bump      = [&base]() { base++; };                     // captures BY REFERENCE
auto all_ref   = [&]() { return base * 2; };                // capture everything used, by reference
auto moved     = [s = std::string("x")]() { return s; };    // init-capture (can std::move into it)

std::function<int(int)> f = add_base;   // type-erased holder for any callable with that signature
```
**Trap:** capturing by reference, then running the lambda after the variable died (for example on another thread) is a dangling reference. Thread code usually captures by value.

---

## Warm-ups (do these before the exercises)

- **W1. Probe playground.** Write a `Probe` struct that prints in all 5 special members and the constructor. Predict, then verify, what each line does: `Probe b = a;`, `Probe c = std::move(a);`, `b = c;`, `b = Probe(9);`, a `std::vector<Probe>` doing 3 `emplace_back`s. Then remove `noexcept` from the move constructor and watch the vector copy instead.
- **W2. `String` class (the classic interview question).** Write `class String` holding a `char*`: a constructor from `const char*`, destructor, copy ctor, copy assign (copy-and-swap), move ctor, move assign, `size()`, `c_str()`. Test with `-fsanitize=address`.
- **W3. RAII lock.** Given `std::mutex m;`, write `class Guard` that locks in the constructor and unlocks in the destructor, non-copyable. (This is `std::lock_guard`.)
- **W4. Template.** Write `template <typename T> void swap_values(T &a, T &b)` using `std::move`, and a class template `Pair<A, B>` with `first()`/`second()`.

<details><summary>W2 solution (study it closely: it's ex01 and ex02 in miniature)</summary>

```cpp
#include <cstring>
#include <utility>
#include <cstdio>

class String {
public:
    String(const char *s = "") : size_(std::strlen(s)), data_(new char[size_ + 1]) {
        std::memcpy(data_, s, size_ + 1);
    }
    ~String() { delete[] data_; }

    String(const String &o) : size_(o.size_), data_(new char[o.size_ + 1]) {
        std::memcpy(data_, o.data_, size_ + 1);
    }
    String(String &&o) noexcept
        : size_(std::exchange(o.size_, 0)), data_(std::exchange(o.data_, nullptr)) {}

    String &operator=(String o) noexcept {   // copy-and-swap: covers copy AND move assignment
        swap(o);
        return *this;
    }
    void swap(String &o) noexcept { std::swap(size_, o.size_); std::swap(data_, o.data_); }

    std::size_t size() const { return size_; }
    const char *c_str() const { return data_ ? data_ : ""; }   // moved-from has nullptr
private:
    std::size_t size_;   // declared before data_: initialised first (init list relies on it)
    char *data_;
};

int main() {
    String a("router"), b = a, c = std::move(a);
    b = c;
    b = b;
    std::printf("%s %s [%s]\n", b.c_str(), c.c_str(), a.c_str());   // router router []
}
```
Notice the member declaration order. `data_(new char[size_ + 1])` uses `size_`, so `size_` must be declared first, because members initialise in declaration order.
</details>

<details><summary>W3 solution</summary>

```cpp
class Guard {
public:
    explicit Guard(std::mutex &m) : m_(m) { m_.lock(); }
    ~Guard() { m_.unlock(); }
    Guard(const Guard &) = delete;
    Guard &operator=(const Guard &) = delete;
private:
    std::mutex &m_;
};
```
</details>

---

## 13. Exercise game plans

### ex01_unique_ptr (≈45 min)
Order:
1. `get()`, `operator*`, `operator->`, `explicit operator bool`. One-liners.
2. `release()`: return the pointer and set the member to `nullptr`. It doesn't delete.
3. `reset(T *p = nullptr)`: save the old pointer, **assign the new one first**, then delete the old one via `del_(old)`. (If the deleter somehow touches this object, it sees a consistent state.)
4. Destructor: `reset()`.
5. Copy ctor and assign: `= delete`.
6. Move ctor: `ptr_(other.release())`, and move the deleter too. Mark it `noexcept`.
7. Move assign: guard `this != &other`, `reset(other.release())`, move the deleter, `return *this`. Mark it `noexcept`.
8. `swap`, then `make_unique_ptr` with `std::forward`.

Traps the tests catch: a non-explicit constructor, missing `noexcept`, self-move destroying the object, a deleter called twice.

### ex02_vector (≈90 min, the most important C++ exercise)
Order:
1. `reserve(new_cap)`: if `new_cap <= cap_`, return. Allocate raw storage, placement-new each element with `std::move_if_noexcept(data_[i])`, destroy the old elements, free the old storage, update the pointer and capacity. (Add the try/catch rollback after the basics pass.)
2. `emplace_back(args...)`: if full, grow (×2, or 1 when empty). Watch the aliasing trap: construct a temporary first when reallocating. Then placement-new at `data_ + size_` and `++size_`.
3. `push_back`: both overloads call `emplace_back`.
4. `pop_back`, `clear()` (destroy in reverse), destructor (`clear()` + `::operator delete`).
5. Copy ctor: delegate to `Vector()` first (the §9 trap), `reserve`, then push each element.
6. Move ctor: `std::exchange` all three members.
7. `operator=(Vector other)`: copy-and-swap. `swap`: swap three members.
8. `at()` throws `std::out_of_range`. The size constructor delegates too.

Run `MODE=asan` constantly. Leaks and double-destroys show up immediately.

### ex03_shared_ptr (≈60 min)
Order:
1. `get()` and `use_count()`, handling a null control block.
2. A private `release()`: take `ctrl_` (set the member to null). If `strong.fetch_sub(1) == 1`, delete the object, then `if (weak.fetch_sub(1) == 1)` delete the block.
3. Destructor calls `release()`. Copy ctor: copy `ctrl_` and `strong.fetch_add(1)` if non-null. Move ctor: `std::exchange`.
4. `operator=(SharedPtr o)`: swap `ctrl_`. `reset()`: `SharedPtr().swap(*this)`.
5. `WeakPtr` from a SharedPtr or a WeakPtr: `weak.fetch_add(1)`. Its destructor: `if (weak.fetch_sub(1) == 1) delete ctrl_`.
6. `lock()`: the CAS loop from §11. On success, construct a SharedPtr with the private adopting constructor.

Run it under `MODE=tsan` too. The tests race `lock()` against the last release.

---

## 14. Interview questions
1. What is RAII? Give three examples from the standard library.
2. Rule of 3 / 5 / 0: what are they, and which do you prefer?
3. Copy constructor vs copy assignment: which one runs for `T b = a;`?
4. What does `std::move` actually do? What state is a moved-from object in?
5. Why should move constructors be `noexcept`? What happens in `std::vector` if they aren't?
6. What's the difference between `std::move` and `std::forward`?
7. What happens if a constructor throws? Is the destructor called?
8. Explain copy-and-swap. What guarantee does it give?
9. `unique_ptr` vs `shared_ptr` vs `weak_ptr`: costs and use cases. How does `make_shared` save an allocation?
10. Is `shared_ptr` thread-safe?
11. How do `shared_ptr` cycles leak, and how do you fix them?
12. What is placement new? Why does `std::vector` need it?
13. Why must templates usually be defined in headers?
14. When does a class need a virtual destructor?
15. Implement a `String` class with correct copy and move semantics (W2), on a whiteboard.

**Now start coding:** `make test EX=ex01_unique_ptr`.
