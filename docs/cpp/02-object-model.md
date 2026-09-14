# C2: The object model (layout, special members, virtual, elision)

**Prepares you for:** `ex03_sso_string`, plus the "what does this cost" half of every C++ interview.
**Assumes:** [C1](01-foundations.md) and [Lesson 02](../lessons/02-cpp-core.md) §1–10 (RAII, rule of 3/5, move semantics).

Lesson 02 taught you *how* to write copy and move operations. This lesson is about **what the
compiler does with your classes**: which special members it generates and when, where the bytes
go, what `virtual` compiles to, when copies vanish entirely, and which kind of polymorphism
fits which job. Senior-level C++ interviews live here.

**Contents**
1. [Special member functions: what the compiler generates](#1-special-member-functions)
2. [Object layout: size, alignment, padding](#2-object-layout-size-alignment-padding)
3. [Objects that point into themselves (SSO)](#3-objects-that-point-into-themselves) → ex03
4. [Inheritance and virtual functions under the hood](#4-inheritance-and-virtual-functions-under-the-hood)
5. [Copy elision, RVO, NRVO, and implicit move](#5-copy-elision-rvo-nrvo-and-implicit-move)
6. [Four kinds of polymorphism](#6-four-kinds-of-polymorphism) → ex07
7. [Multiple inheritance, virtual inheritance, casts, RTTI](#7-multiple-inheritance-virtual-inheritance-casts-rtti)
8. [pImpl, ABI and compile-time firewalls](#8-pimpl-abi-and-compile-time-firewalls)
9. [Warm-ups](#warm-ups)
10. [Exercise game plan](#exercise-game-plan)
11. [Interview questions](#interview-questions)

---

## 1. Special member functions

There are six: default constructor, destructor, copy constructor, copy assignment, move
constructor, move assignment. The compiler declares some of them for you, depending on what
**you** declared. Memorise this table (it's Howard Hinnant's, and interviewers use it):

| You declare → | default ctor | dtor | copy ctor | copy assign | move ctor | move assign |
|---|---|---|---|---|---|---|
| nothing | defaulted | defaulted | defaulted | defaulted | defaulted | defaulted |
| any constructor | **not declared** | defaulted | defaulted | defaulted | defaulted | defaulted |
| destructor | defaulted | *yours* | defaulted ⚠ | defaulted ⚠ | **not declared** | **not declared** |
| copy ctor | **not declared** | defaulted | *yours* | defaulted ⚠ | **not declared** | **not declared** |
| copy assign | defaulted | defaulted | defaulted ⚠ | *yours* | **not declared** | **not declared** |
| move ctor | **not declared** | defaulted | **deleted** | **deleted** | *yours* | **not declared** |
| move assign | defaulted | defaulted | **deleted** | **deleted** | **not declared** | *yours* |

⚠ = generated, but deprecated. Relying on it is a smell.

**The two consequences that bite:**
1. **Declaring a destructor silently kills moves.** "Not declared" means overload resolution picks
   the *copy* constructor for rvalues too. Your class still compiles, but every `std::move` quietly copies.
   ```cpp
   struct Buffer {
       std::vector<char> data;
       ~Buffer() { log("bye"); }      // just added logging...
   };
   std::vector<Buffer> v; v.push_back(Buffer{});  // ...and now this deep-copies the vector
   ```
   Fix: `Buffer(Buffer&&) = default; Buffer& operator=(Buffer&&) = default;` (then the copies become deleted, so default those too if you want them).
2. **Declaring a move operation deletes the copies.** Good for move-only types, surprising otherwise.

**Rule of zero.** The best class declares *none* of the six. Hold resources in members that manage
themselves (`std::string`, `std::vector`, `std::unique_ptr`), and every generated operation is correct automatically.
Write the five only in the *one* low-level class that manages a raw resource (ex03, ex02_vector).

**`= default` and `= delete`**
```cpp
class Socket {
public:
    Socket(const Socket &) = delete;              // non-copyable
    Socket &operator=(const Socket &) = delete;
    Socket(Socket &&) noexcept;                   // movable
    Socket &operator=(Socket &&) noexcept;
    ~Socket();
};
void only_double(double);
void only_double(int) = delete;                   // any function can be deleted: blocks the int overload
```

**Defaulted doesn't mean trivial.** `= default` means "memberwise". For a member of type
`std::string` that calls `std::string`'s copy constructor. It's *trivial* (a plain `memcpy`)
only if every member and base is trivial too. `std::is_trivially_copyable_v<T>` tells you when
`memcpy` is legal. That's what `std::vector` uses to turn a reallocation into one `memmove`.

---

## 2. Object layout: size, alignment, padding

Every type has an **alignment**: its address must be a multiple of `alignof(T)`. The compiler
inserts padding so each member lands on its alignment, and rounds `sizeof` up to a multiple of the largest one.

```cpp
struct Bad  { char a; double d; char b; int i; };   // sizeof 24
//            a . . . . . . . d d d d d d d d b . . . i i i i
struct Good { double d; int i; char a; char b; };   // sizeof 16
//            d d d d d d d d i i i i a b . .
```
Rule of thumb: **order members from largest alignment to smallest.** In a vector of a million
`Bad`s that's 8 MB of padding. Check with `sizeof`, `alignof` and `offsetof`, or `pahole` on a binary with debug info.

**Related facts**
- `sizeof` of an empty class is **1**: two distinct objects must have distinct addresses.
- **Empty base optimisation (EBO):** an empty *base* class takes 0 bytes. That's how `std::unique_ptr<T, EmptyDeleter>` is still one pointer wide. C++20 `[[no_unique_address]]` does the same for members.
- A class with any virtual function gets a hidden **vptr** (8 bytes, usually at offset 0).
- `alignas(64) struct Counter { std::atomic<long> n; };` pads it to a cache line, which avoids *false sharing* between threads (Lesson 03).
- **Bit-fields** (`unsigned flags : 3;`) pack tightly, but their layout and endianness are implementation-defined. Don't use them to map wire formats.
- **Packed structs** (`__attribute__((packed))`) remove padding, but taking a reference to a misaligned member is UB, and on some CPUs it traps. Parse wire data with `memcpy` into aligned structs instead (C5 §3).

**Standard-layout and trivially copyable**, the two properties that matter for interop:
- *Standard-layout* (no virtuals, all members under the same access control, no reference members, and so on): the first member is at offset 0, the layout matches C, and `offsetof` is valid.
- *Trivially copyable*: bytes can be `memcpy`'d into another object of the same type. Required for `memcpy`, shared memory and `std::atomic<T>`.

---

## 3. Objects that point into themselves

Most objects can be moved around in memory by copying their members. **Self-referential objects
can't**, and it's a classic bug source.

libstdc++'s `std::string` stores short strings *inside the object* (the small-string optimisation):
```
std::string (32 bytes on libstdc++)
┌──────────┬──────────┬────────────────────────────────┐
│ char *p  │ size_t n │ union { size_t cap; char buf[16]; } │
└────┬─────┴──────────┴────────────────────────────────┘
     │ small string: p points at buf, INSIDE this object
     │ large string: p points at the heap
```

Now a memberwise copy of a small string:
```cpp
std::string a = "eth0";      // a.p == &a.buf
std::string b = a;           // if generated: b.p == &a.buf  ← points into a!
```
It works until `a` is destroyed or modified. **Every special member of a self-referential class
must re-point internal pointers at its own storage.** The same trap appears in intrusive list
heads that point to themselves, in iterators cached inside a container, in `std::function`'s small
buffer (ex07), and in C structs holding `p = this->buffer`.

That's why:
- a "move" of a small SSO string is a byte copy, not a pointer steal;
- `swap` on SSO types can't just swap members;
- such types are **not** trivially copyable, and not relocatable with `memcpy`.

libc++ avoids the self-pointer altogether: a flag bit says "short", and `data()` computes the
buffer address each time. That's slightly slower access, but a smaller object (24 bytes) and
safe memberwise relocation. It's a good trade-off to be able to discuss.

---

## 4. Inheritance and virtual functions under the hood

```cpp
struct Shape {
    virtual ~Shape() = default;
    virtual double area() const = 0;     // pure virtual: Shape is abstract
    virtual void scale(double k) { }
};
struct Circle final : Shape {
    double r = 1;
    double area() const override { return 3.14159 * r * r; }
};
```

**What the compiler builds** (Itanium C++ ABI, used by gcc and clang on Linux):
```
Circle object                     Circle's vtable (one per class, read-only data)
┌─────────────┐                   ┌──────────────────────────┐
│ vptr ───────┼──────────────────▶│ offset-to-top, typeinfo  │
│ double r    │                   │ &Circle::~Circle         │
└─────────────┘                   │ &Circle::area            │
                                  │ &Shape::scale            │ (not overridden)
                                  └──────────────────────────┘
```
A virtual call `s->area()` compiles to: load the vptr from the object, load the function pointer
from a fixed slot, then make an indirect call. That's **two memory loads plus an indirect branch**.

**The real cost isn't those loads.** It's that the compiler usually **can't inline** through a
virtual call, and inlining is what unlocks every other optimisation. Also 8 bytes per object, and a possible
branch mispredict. **Devirtualisation** happens when the compiler can prove the dynamic type:
`final` classes or methods, a local object of known type, or whole-program analysis with LTO.

**The rules interviewers test**
- **Virtual destructor.** Deleting a derived object through a `Base*` whose destructor isn't virtual is **UB** (typically the derived destructor never runs). Rule: a base class meant for polymorphic use has a public virtual destructor, *or* a protected non-virtual one.
- **`override`** makes the compiler check that you really override something. Without it, a signature typo (`area()` without `const`) silently creates a *new* function.
- **Virtual calls in constructors and destructors** dispatch to the class *currently being built or destroyed*, not the most-derived one. The derived part doesn't exist yet (or any more). Calling a pure virtual there aborts with "pure virtual method called".
- **Object slicing:**
  ```cpp
  Circle c; c.r = 5;
  Shape s = c;            // won't compile here (Shape is abstract), but with a concrete base:
  Base b = derived;       // copies ONLY the Base part; b's vptr is Base's. Polymorphism is gone
  void f(Base b);         // slicing on every call
  catch (Base e) {}       // slicing: catch by const& instead
  ```
  Polymorphism needs **pointers or references**.
- **Name hiding.** A function named `f` in a derived class hides *all* base overloads of `f`, virtual or not. Fix it with `using Base::f;`.
  ```cpp
  struct B { void f(int); void f(double); };
  struct D : B { void f(int); };
  D d; d.f(1.5);          // calls D::f(int) with 1! B::f(double) is hidden
  ```
- **Default arguments are bound statically**, from the static type of the call expression. Don't give virtual functions default arguments.
- **Access:** you can override a private virtual. That's the "Non-Virtual Interface" pattern: a public non-virtual `run()` calls a private virtual `do_run()`, so the base controls pre- and post-conditions.

---

## 5. Copy elision, RVO, NRVO, and implicit move

```cpp
struct Big { Big(); Big(const Big&); Big(Big&&); };

Big make() { return Big(); }            // (1) returns a prvalue
Big make_named() { Big b; return b; }  // (2) returns a named local
Big x = make();                         // (3)
```

**(1) and (3): guaranteed copy elision (C++17).** A prvalue (a temporary expression) of the
same type initialises the target *directly*. There is no temporary to copy or move from. It's
not an optimisation but the language rule, so it works even if `Big` is non-copyable **and** non-movable.
```cpp
std::mutex make_mutex() { return std::mutex(); }   // legal since C++17
```

**(2): Named RVO (NRVO).** Allowed but not guaranteed. In practice gcc and clang do it whenever
all return paths return the same local. If they can't, the return is an **implicit move**
(a local named in a `return` is treated as an rvalue first). So returning a local is never a copy for a movable type.

**Pessimisations to recognise:**
```cpp
Big bad1() { Big b; return std::move(b); }    // DISABLES NRVO: forces a move (gcc: -Wpessimizing-move)
Big bad2(bool c) { Big a, b; return c ? a : b; }   // ?: is not a plain name: COPY. Use if/else with two returns
const Big bad3();                              // const return value: callers can't move from it
Big bad4(Big param) { return param; }          // OK: implicit move (can't elide a parameter)
Big bad5() { return member_; }                 // copy: members aren't implicitly moved (correct: it's not yours)
```

**Checking understanding:** in `Big f() { Big b; if (x) return b; Big c; return c; }` NRVO
is impossible (two different named objects), so each return is a move.

---

## 6. Four kinds of polymorphism

"Polymorphism" means one interface with many implementations. C++ offers four mechanisms, and
choosing among them is a design interview staple:

| | Mechanism | Dispatch | Open to new types? | Cost | Example |
|---|---|---|---|---|---|
| **Virtual functions** | inheritance | runtime, vtable | yes (new subclasses) | vptr per object, indirect call, usually heap + pointer | plugin interfaces, driver ops |
| **Templates** | "duck typing" at compile time | compile time | yes | code bloat, compile time, no runtime heterogeneity | `std::sort(first, last, cmp)` |
| **`std::variant` + `std::visit`** | closed set of types | runtime, jump table | **no** (fixed list), but new *operations* are easy | size of largest alternative, no heap | packet = `variant<Arp, Ipv4, Ipv6>` |
| **Type erasure** | template constructor + hidden vtable | runtime | yes, and **no inheritance needed** | indirect call, maybe heap (SBO avoids) | `std::function`, `std::any`, ex07 |

**CRTP**, static polymorphism through a base template, is covered in C4 and ex05.

```cpp
// variant: a closed hierarchy without inheritance, pointers or heap
struct Arp { /*...*/ }; struct Ipv4 { /*...*/ }; struct Ipv6 { /*...*/ };
using Packet = std::variant<Arp, Ipv4, Ipv6>;

template <class... Fs> struct overloaded : Fs... { using Fs::operator()...; };
template <class... Fs> overloaded(Fs...) -> overloaded<Fs...>;   // deduction guide (not needed in C++20)

void handle(const Packet &p) {
    std::visit(overloaded{
        [](const Arp &a)  { /* ... */ },
        [](const Ipv4 &v) { /* ... */ },
        [](const Ipv6 &v) { /* ... */ },
    }, p);    // forgetting an alternative is a COMPILE error: a real advantage over virtual
}
```

**How to choose, in one breath:** a fixed set of types and many operations → `variant`. An
open set of types and a fixed interface → virtual, or type erasure if you don't want to force a base class
on implementers. Performance-critical and the type is known at compile time → templates.

---

## 7. Multiple inheritance, virtual inheritance, casts, RTTI

```cpp
struct Readable { virtual ~Readable() = default; virtual int read() = 0; long r_stats; };
struct Writable { virtual ~Writable() = default; virtual void write(int) = 0; long w_stats; };
struct Pipe : Readable, Writable { int read() override; void write(int) override; };
```
```
Pipe object
┌────────────────────┐  ← Pipe*, Readable*   (same address)
│ vptr (Readable)    │
│ r_stats            │
├────────────────────┤  ← Writable*          (address + 16)
│ vptr (Writable)    │
│ w_stats            │
└────────────────────┘
```
- Converting `Pipe*` → `Writable*` **adjusts the pointer** by an offset. That's why `static_cast`ing between
  the two, or `reinterpret_cast`, or casting through `void*`, can give a wrong address.
- Calling `write` through a `Writable*` on a `Pipe` goes through a *thunk* that adjusts `this` back.

**The diamond**
```cpp
struct Device { int id; };
struct Nic : Device {}; struct Storage : Device {};
struct SmartNic : Nic, Storage {};      // TWO Device subobjects: d.id is ambiguous
struct Nic2 : virtual Device {}; struct Storage2 : virtual Device {};
struct SmartNic2 : Nic2, Storage2 {};   // ONE shared Device, found via a vbase offset at runtime
```
Virtual inheritance costs an extra indirection to reach the base, and the *most-derived* class
constructs the virtual base. Most style guides allow multiple inheritance only from pure interfaces.

**Casts in class hierarchies**
- `static_cast<Derived*>(base_ptr)`: no runtime check. UB if the object isn't really a `Derived`.
- `dynamic_cast<Derived*>(base_ptr)`: checked using RTTI. Returns `nullptr` on failure (a reference version throws `std::bad_cast`). Requires a polymorphic type. The cost is a walk of the type hierarchy, sometimes involving string compares across shared libraries. It's often a sign that a virtual function is missing.
- `typeid(*p)` gives `std::type_info` for the dynamic type.
- `-fno-rtti` (common in embedded and games) removes `dynamic_cast` and `typeid`, and shrinks the binary.

---

## 8. pImpl, ABI and compile-time firewalls

```cpp
// widget.hpp: what clients see
class Widget {
public:
    Widget();
    ~Widget();                              // must be declared here and DEFINED in widget.cpp
    Widget(Widget &&) noexcept;
    Widget &operator=(Widget &&) noexcept;
    void draw();
private:
    struct Impl;                            // incomplete type
    std::unique_ptr<Impl> impl_;
};

// widget.cpp
struct Widget::Impl { std::vector<Point> points; HeavyDependency dep; };
Widget::Widget() : impl_(std::make_unique<Impl>()) {}
Widget::~Widget() = default;                // Impl is complete HERE, so unique_ptr can delete it
Widget::Widget(Widget &&) noexcept = default;
Widget &Widget::operator=(Widget &&) noexcept = default;
void Widget::draw() { /* use impl_->points */ }
```
- **Why:** changing `Impl` doesn't recompile clients (a compile firewall), and `sizeof(Widget)` never changes, so shared library ABI stays stable.
- **The classic error:** defaulting the destructor *in the header* fails with "invalid application of sizeof to incomplete type", because `unique_ptr`'s deleter needs the complete `Impl`.
- **Cost:** a heap allocation per object and a pointer hop on every call.

**ABI (application binary interface)**, which a library must keep stable across versions: class layout, vtable
order, name mangling and calling conventions. Adding a data member or a virtual function to a public class breaks ABI.
That's why libstdc++ kept the COW `std::string` for years after C++11 banned it (the "dual ABI", `_GLIBCXX_USE_CXX11_ABI`).

---

## Warm-ups

- **W1. The table, empirically.** Write `Probe` with printing constructors (Lesson 02 W1), then a `Holder { Probe p; }`. Add `~Holder() {}` and show that `Holder h2 = std::move(h1);` now copies `p`. Fix it with `= default` moves.
- **W2. Layout.** Predict `sizeof` and `alignof` for `struct { char; double; char; }`, `struct { double; char; char; }`, `struct Empty {}`, `struct D : Empty { int x; }`, and a class with one virtual function and one `int`. Verify, then use `offsetof` on the first one.
- **W3. The vtable, seen.** On [godbolt](https://godbolt.org) with `-O2`, compile `int call(Shape &s) { return s.area(); }`. Find the vptr load and the indirect `call`. Then mark `Circle` `final` and write `int call(Circle &c)`, and watch it inline.
- **W4. Slicing and hiding.** Write the `B`/`D` name-hiding example from §4 and a slicing example with a concrete base. Fix both.
- **W5. Elision lab.** Using `Probe`, count constructor calls for each function in §5 (including `bad1` and `bad2`). Compile once with `-fno-elide-constructors` (it only affects non-guaranteed elision) and compare.
- **W6. variant.** Model `Shape = variant<Circle, Rect>` with `area()` via `std::visit`, then the same with virtual functions. Compare `sizeof` of a `vector` element, and what it takes to add a new shape versus a new operation.

<details><summary>W2 answers (x86-64 Linux)</summary>

24/8, 16/8, 1/1, 4/4 (EBO: the `Empty` base takes no space), 16/8 (vptr + int + 4 bytes of padding).
</details>

<details><summary>W5 key results</summary>

`make()` and `Big x = make()`: 1 constructor, always. `make_named()`: 1 constructor with NRVO; with
`-fno-elide-constructors`, 1 constructor + 1 move. `bad1`: 1 constructor + 1 move (NRVO blocked).
`bad2`: 2 constructors + 1 **copy**.
</details>

---

## Exercise game plan

### ex03_sso_string (≈2 h, the most important exercise in this track)
1. Do Lesson 02 **W2** (the heap-only `String`) first, if you haven't.
2. Read the header comment twice. Draw the four fields for a small and a large string.
3. Make the constructors work: `(const char*, size_t)` decides small vs heap. Run `make test EX=sso T=short` and `T=long`.
4. Destructor: free only if `!is_small()`.
5. Copy constructor: delegate to `(data, size)`. Run `T=copy_small`: this is the self-pointer test.
6. Move constructor: branch on `other.is_small()`. Leave `other` as a valid empty small string.
7. Assignment: build a temporary, then `swap`. **`swap` is the hard part.** Pointer-swapping is only valid for heap buffers, so handle the four small/large combinations. A temporary `char[16]` makes it clean.
8. `grow_to`, `push_back`, `append`. For `append`, the argument can point *into your own buffer*: copy the new bytes into the new block **before** freeing the old one.
9. `make MODE=asan test EX=sso` must pass. Then `git diff main solutions -- modules/08-cpp-mastery/ex03_sso_string`.

---

## Interview questions

1. Which special member functions does the compiler generate if you declare only a destructor? What breaks?
2. What's the rule of zero, and why is it preferred over the rule of five?
3. What does `= default` generate? When is a defaulted copy "trivial"?
4. Why is `sizeof(struct { char; double; char; })` 24? How do you reduce it?
5. What's the empty base optimisation? Where does the standard library rely on it?
6. Explain the small-string optimisation. Why can't an SSO string be moved with `memcpy`?
7. Draw the memory layout of an object with virtual functions. What happens, step by step, in a virtual call?
8. What's the actual performance cost of virtual functions? How can the compiler devirtualise?
9. Why does a polymorphic base class need a virtual destructor? What happens without one?
10. What happens when you call a virtual function from a constructor?
11. What is object slicing? Give two ways it happens by accident.
12. What is name hiding, and how do you fix it?
13. What's guaranteed copy elision in C++17? Show code that compiles only because of it.
14. What's NRVO? Why is `return std::move(local);` a pessimisation?
15. Compare virtual functions, templates, `std::variant` and type erasure. When do you use each?
16. How does multiple inheritance lay out an object? Why does casting change the pointer value?
17. What problem does virtual inheritance solve, and what does it cost?
18. `static_cast` vs `dynamic_cast` for downcasting? What does `dynamic_cast` need, and what does it cost?
19. What's pImpl? Why must the destructor be defined in the `.cpp`?
20. What is ABI compatibility? Name three changes that break it.

**Now start coding:** `make test EX=ex03_sso_string`.
