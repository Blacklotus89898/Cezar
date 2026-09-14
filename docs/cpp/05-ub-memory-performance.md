# C5: Undefined behaviour, memory, and performance

**Prepares you for:** `ex08_flat_hash_map`, the debugging lab ([Lesson 06](../lessons/06-debugging.md)), and every "why is this slow / why does this crash only in release" question.
**Assumes:** [C1](01-foundations.md)–[C4](04-templates.md) and [Lesson 03](../lessons/03-concurrency.md).

Two things separate C++ engineers who've shipped systems code from those who haven't: they
**fear undefined behaviour correctly** (they know it's not "it'll probably just crash"), and they
**reason about performance from the hardware up**, then measure. This lesson covers both.

**Contents**
1. [What undefined behaviour really is](#1-what-undefined-behaviour-really-is)
2. [The UB catalogue](#2-the-ub-catalogue)
3. [Strict aliasing, type punning, alignment, endianness](#3-strict-aliasing-type-punning-alignment-endianness)
4. [Memory: stack, heap, allocators, pmr](#4-memory-stack-heap-allocators-pmr)
5. [Error handling: exceptions, codes, expected, and what noexcept buys](#5-error-handling-strategies-and-their-costs)
6. [Performance from the hardware up](#6-performance-from-the-hardware-up) → ex08
7. [Hash tables and memory layout](#7-hash-tables-and-memory-layout) → ex08
8. [Measuring: benchmarks and profilers](#8-measuring-benchmarks-and-profilers) → ex08
9. [Compiler flags that matter](#9-compiler-flags-that-matter)
10. [Warm-ups](#warm-ups)
11. [Exercise game plan](#exercise-game-plan)
12. [Interview questions](#interview-questions)

---

## 1. What undefined behaviour really is

The standard sorts non-portable behaviour into three levels:

| Kind | Meaning | Example |
|---|---|---|
| **implementation-defined** | the implementation picks, and documents it | `sizeof(long)`, whether `char` is signed, `>>` of a negative number (before C++20) |
| **unspecified** | one of several valid outcomes, not documented | order of evaluation of function arguments |
| **undefined** | the standard places **no requirements on the entire program** | signed overflow, out-of-bounds access, data races |

UB isn't "the operation produces garbage". The compiler **may assume UB never happens** and optimise on that
assumption. The consequences can travel *backwards in time* and far from the bug:

```cpp
int table[4];
bool exists(int v) {
    for (int i = 0; i <= 4; ++i)          // off-by-one: reads table[4]
        if (table[i] == v) return true;
    return false;
}
// gcc -O2 has compiled this to `return true;`. Reaching i == 4 would be UB,
// so the loop "must" return true before then.
```

```cpp
void poll(Device *dev) {
    int status = dev->status;   // dereference: so dev != nullptr, says the optimiser
    if (!dev) return;           // ...so this check is dead code, and is DELETED
    // (this exact pattern caused a Linux kernel exploit, CVE-2009-1897)
}
```

```cpp
bool will_overflow(int x) { return x + 1 < x; }   // compiles to `return false;`
for (int i = 0; i != n; i += 2) {}                // odd n: i overflows (UB), so the compiler may assume n is even
```

**Why UB exists:** it lets the compiler skip checks (bounds, overflow, null) and pick the fastest
representation on each platform. The deal is that *you* guarantee these things never happen, and the tools help you verify it.

**Tools**
- `-fsanitize=address` (ASan): out-of-bounds, use-after-free, double free, leaks. About 2x slowdown.
- `-fsanitize=undefined` (UBSan): overflow, bad shifts, null, misalignment, invalid enum or bool values.
- `-fsanitize=thread` (TSan): data races. 5–15x slowdown.
- `-D_GLIBCXX_ASSERTIONS`: bounds-checked `operator[]` and more, cheap enough for testing builds.
- `-Wall -Wextra -Wshadow -Wconversion`, plus clang-tidy and static analysers.
- The repo's `make MODE=asan` and `make MODE=tsan` wire these up for you.

---

## 2. The UB catalogue

Know at least ten of these by heart, with an example each.

**Memory and lifetime**
1. Out-of-bounds read or write (including `v[v.size()]` and `*end()`).
2. Use after free / use after scope (dangling pointers, references, `string_view`, iterators).
3. Double `delete`, or `delete` of memory not from `new` (`delete` on `malloc`'d memory, `delete` vs `delete[]` mismatch).
4. Dereferencing a null pointer.
5. Reading an uninitialised variable (a local `int x; if (x)`). Also a `bool` that's neither 0 nor 1.
6. Deleting a derived object through a base pointer without a virtual destructor.
7. Using an object outside its lifetime (after an explicit destructor call, or in raw storage before placement new).

**Arithmetic**
8. Signed integer overflow (`INT_MAX + 1`, `-INT_MIN`, `INT_MIN / -1`, `abs(INT_MIN)`).
9. Division or modulo by zero.
10. Shifting by a negative amount or by `>=` the bit width (`1u << 32`). Left-shifting a negative value (UB before C++20).
11. Float-to-int conversion out of range (`(int)1e10`).

**Types**
12. Strict aliasing violations (§3).
13. Misaligned access (`*(uint32_t*)(buf + 1)` on a packed buffer).
14. Modifying a `const` object (via `const_cast`), or modifying a string literal.
15. `static_cast` down to the wrong derived type.
16. Calling a function through a pointer of the wrong function type.

**Language and library**
17. Data races: two threads, one writing, no synchronisation.
18. Flowing off the end of a non-void function (other than `main`).
19. Violating a library precondition: a non-strict-weak-ordering comparator, `front()` on an empty vector, modifying a `std::set` key, `std::string_view` built from `nullptr`.
20. ODR violations: two different definitions of the same inline function or class in different TUs.
21. Infinite recursion / stack overflow (formally, resource exhaustion).
22. `memcpy` with overlapping ranges (use `memmove`).

---

## 3. Strict aliasing, type punning, alignment, endianness

**The strict aliasing rule.** You may only access an object through a glvalue of:
- its own type (ignoring cv-qualifiers), or the signed/unsigned variant of it;
- `char`, `unsigned char` or `std::byte` (which can inspect any object's bytes).

Everything else is UB, so the compiler may assume an `int*` and a `float*` never point to the same memory:
```cpp
void scale(int *counts, float *factor, int n) {
    for (int i = 0; i < n; ++i) counts[i] *= *factor;   // *factor can be loaded ONCE, before the loop:
}                                                        // writing an int can't change a float

float f = 1.0f;
std::uint32_t bits = *(std::uint32_t *)&f;   // UB: reads a float through a uint32_t lvalue
```

**Type punning, the legal ways**
```cpp
std::uint32_t bits;
std::memcpy(&bits, &f, sizeof bits);              // C++17: always legal, and compilers turn it into one mov
auto bits2 = std::bit_cast<std::uint32_t>(f);     // C++20: the same, constexpr, and checks the sizes match

union U { float f; std::uint32_t u; };            // reading the non-active member: legal in C, UB in C++
                                                  // (gcc documents it as working; don't rely on it portably)
```

**Parsing wire formats without UB** (Lesson 05's packet parsing does this):
```cpp
struct Ipv4Header { std::uint8_t ver_ihl, tos; std::uint16_t total_len; /* ... */ };
static_assert(std::is_trivially_copyable_v<Ipv4Header>);

bool parse(const std::uint8_t *pkt, std::size_t len, Ipv4Header &out) {
    if (len < sizeof out) return false;            // bounds FIRST
    std::memcpy(&out, pkt, sizeof out);            // no aliasing or alignment problem
    out.total_len = ntohs(out.total_len);          // network byte order → host
    return true;
}
// NOT: auto *h = reinterpret_cast<const Ipv4Header *>(pkt);   // aliasing + alignment UB, even though it "works" on x86
```

**Alignment.** Loading a `uint32_t` from an odd address is UB. It works on x86 (usually), traps on some
ARM and SPARC targets, and lets the vectoriser emit aligned SIMD instructions that crash. `memcpy` avoids it.

**Endianness.** x86 and most ARM are little-endian; network byte order is big-endian. Convert at the
boundary (`htons`/`ntohl`, or C++23 `std::byteswap`), and C++20 `std::endian::native` tells you at compile time.
Never `memcpy` a multi-byte integer onto the wire without converting.

**Object lifetime and `memcpy`.** `memcpy` into an object is legal only for **trivially copyable** types.
Before C++20, even `malloc` + `memcpy` of an `int` array was technically murky. C++20's "implicit
object creation" made `malloc`/`memcpy`/`mmap` of implicit-lifetime types officially well-defined.

---

## 4. Memory: stack, heap, allocators, pmr

| | Stack | Heap |
|---|---|---|
| Allocation | move the stack pointer: ~free | `malloc`/`new`: ~20–100 ns, may take a lock or a syscall |
| Size | small, fixed (8 MB main thread on Linux, often KBs on embedded) | large |
| Lifetime | scope | manual / RAII |
| Locality | excellent (hot in cache) | depends on the allocator and fragmentation |
| Failure | stack overflow → crash (or silent corruption without guard pages) | `std::bad_alloc`, or the OOM killer |

**Why heap allocation hurts in hot paths:** the time taken, allocator lock contention between threads, memory fragmentation over
long uptimes, and non-deterministic latency. That's why many embedded and networking codebases **forbid allocation after
initialisation**. Pool packets, preallocate buffers, and use fixed-capacity containers.

**Allocation-avoiding techniques**
- `reserve()` up front. Reuse containers: `v.clear()` keeps the capacity.
- Small buffer optimisation: `std::string` (ex03), `std::function` (ex07), `absl::InlinedVector`, `boost::small_vector`.
- Arenas (bump allocators): allocate by incrementing a pointer, and free everything at once (per request, per packet batch, per frame).
- Pools / free lists: fixed-size blocks, O(1) allocate and free (Lesson 01 ex04 builds one in C).
- Object reuse: keep a free list of `Session` objects instead of `new`/`delete` on every connection.

**std::pmr (polymorphic memory resources, C++17)** lets standard containers use an arena without changing their type per allocator:
```cpp
#include <memory_resource>
std::array<std::byte, 64 * 1024> buf;                            // on the stack
std::pmr::monotonic_buffer_resource arena(buf.data(), buf.size(),
                                          std::pmr::null_memory_resource());   // no fallback: fail loudly
std::pmr::vector<std::pmr::string> names(&arena);                // vector AND its strings use the arena
names.emplace_back("eth0");                                      // no malloc at all
// arena destructor releases everything at once; individual deallocations are no-ops
```
Other resources: `unsynchronized_pool_resource` and `synchronized_pool_resource` (thread-safe).
The cost: a virtual call per allocation (still far cheaper than `malloc`), and 8 extra bytes per container for the resource pointer.

**Smart pointer costs, to recite:** `unique_ptr<T>` is the size of a raw pointer and has zero overhead.
`shared_ptr<T>` is two pointers, plus a control block with **atomic** reference counts (so copying one is an atomic
increment), and `make_shared` puts object and control block in one allocation.
Pass `shared_ptr` by `const&` (or pass `T&`) unless you're sharing ownership.

---

## 5. Error handling strategies and their costs

| Strategy | Happy-path cost | Error-path cost | Notes |
|---|---|---|---|
| **Exceptions** | ~zero ("zero-cost" table-based unwinding: no checks on the normal path) | **expensive**: allocation, unwinding through tables, ~1 µs+ | can't be ignored; separates error handling from logic; bigger binaries; unpredictable latency |
| **Error codes / `bool`** | a branch per call | cheap | easy to ignore (`[[nodiscard]]` helps); clutters code |
| **`std::optional<T>`** | a branch | cheap | no error *detail* |
| **`std::expected<T, E>`** (C++23, or `tl::expected`) | a branch | cheap | value or error, composes (`and_then`, `transform`) |
| **`std::error_code`** | a branch | cheap | categories for OS/library errors, used by `<system_error>` and `<filesystem>` |
| **abort / `assert`** | zero | the process dies | for violated invariants (bugs), not expected failures |

**Where each fits:** exceptions for constructor failures and rare, far-propagating failures in general
application code. Codes, `expected` or `optional` for expected failures, hot paths, and codebases built with
`-fno-exceptions` (common in embedded, games and kernels, and the Google style guide historically). `assert` for bugs.

**What `noexcept` buys**
- **Semantics:** if an exception escapes a `noexcept` function, `std::terminate` is called. No unwinding past that point is promised.
- **Library behaviour:** `std::vector` reallocation, `std::swap` and other algorithms pick move over copy only for `noexcept` moves (`std::move_if_noexcept`). This is the big one.
- **Codegen:** callers don't need landing pads for that call, so binaries are slightly smaller and there's sometimes more inlining.
- **Rules:** mark moves, swaps, destructors (already implicitly) and simple getters `noexcept`. Don't mark a function `noexcept` if it can really throw, like `std::bad_alloc` from a push.
- `noexcept(expr)` is also an *operator* asking "could this throw?": `noexcept(std::is_nothrow_move_constructible_v<T>)` (ex06).

---

## 6. Performance from the hardware up

**The workflow:** measure → find the hot spot → form a hypothesis about *why* (cache? branches? allocation? locks?) →
change one thing → measure again. Guessing without a profiler is how people spend a week optimising the wrong function.

### Cache and locality
```cpp
// Array of structs (AoS): iterating over one field drags the whole struct into cache
struct Particle { double x, y, z, vx, vy, vz; char name[32]; bool alive; };
std::vector<Particle> ps;

// Struct of arrays (SoA): the hot loop touches only the arrays it needs. Denser, and it vectorises
struct Particles { std::vector<double> x, y, z, vx, vy, vz; std::vector<bool> alive; };
```
- Traverse multi-dimensional arrays **row by row** (in memory order). Column-by-column over a big matrix can be 10x slower (the repo's `perf09_cache.c` lab shows it).
- Keep hot data together and cold data elsewhere: store rarely-used fields behind a pointer.
- Contiguous beats linked (C3 §1). Flat maps beat node maps (§7).

### Branch prediction
```cpp
for (int x : data) if (x >= 128) sum += x;     // random data: ~50% mispredicts; sorted data: several times faster
sum += (x >= 128) * x;                          // branchless alternative; compilers often emit cmov anyway
if (err) [[unlikely]] handle_error();           // C++20 hints (gcc has __builtin_expect)
```

### False sharing (Lesson 03)
Two threads writing *different* variables that share a 64-byte cache line bounce that line between cores.
```cpp
struct alignas(64) PerCpuCounter { std::atomic<std::uint64_t> packets{0}; };   // one cache line each
std::array<PerCpuCounter, 16> counters;
```

### The optimiser's view
- **Inlining** is the gateway optimisation. Things that block it: virtual calls, function pointers, `std::function`, calls across TUs (without LTO), and very large functions.
- **Aliasing** blocks vectorisation: the compiler must assume `out[i]` may overlap `in[j]`. Local copies, `__restrict`, or proving non-overlap help.
- **`const` does not help the optimiser** much (it can be cast away). Value semantics and locals do.
- **Small, simple loops over contiguous arrays vectorise.** Check with `-fopt-info-vec` (gcc).

### Copies you didn't notice
```cpp
for (auto s : strings)                // copy per element: use const auto&
void f(std::vector<int> v);           // copy per call, if the caller passes an lvalue
std::map<std::string, int> m; m["key"];   // std::string constructed per lookup (use std::less<> and string_view)
auto it = std::find(v.begin(), v.end(), std::string("x"));   // temporary per call
std::string s = a + b + c + d;        // intermediate temporaries (reserve + append in hot paths)
```

---

## 7. Hash tables and memory layout

`std::unordered_map` is **node-based**: every element is a separate heap allocation, reached through a
bucket array. The standard's API forces this (references must survive a rehash, and there's a bucket interface).
The price is at least one pointer hop per lookup, and poor locality.

**Open addressing** stores elements in one flat array:
```
capacity = 8 (power of two)            ctrl:  [E][F][F][D][F][E][E][F]
slot = mix(hash(key)) & 7              slots: [ ][a][b][ ][c][ ][ ][d]
                                                   E = empty, F = full, D = deleted (tombstone)
lookup(k): i = slot(k); while ctrl[i] != E: if ctrl[i]==F && slots[i].key==k → found; i = (i+1) & 7
```
- **Linear probing:** check the next slot. It's the most cache-friendly, with *primary clustering* as the downside. Quadratic probing and Robin Hood hashing are alternatives. SwissTable (absl) probes in groups of 16 control bytes with SIMD.
- **Power-of-two capacity** turns `%` into `&`, but uses only the **low bits**, so the hash must be mixed: `std::hash<int>` is the identity in libstdc++.
- **Load factor:** keep (full + deleted) / capacity ≤ ~0.75–0.875. There must always be an empty slot, or lookups for missing keys never terminate.
- **Tombstones:** erasing can't just empty a slot, or the keys that probed past it become unreachable. Mark it deleted. Inserts may *reuse* the first tombstone, but only after confirming the key isn't further along. A rehash drops them all.
- **Trade-offs versus `unordered_map`:** 2–5x faster lookups and fewer allocations, but pointers and references are invalidated on rehash, and large values move during rehash (store them behind a `unique_ptr` if they're huge or must not move).

That's ex08. Its benchmark prints the comparison. Run it with `MODE=release`.

---

## 8. Measuring: benchmarks and profilers

**Microbenchmarks lie easily.** Rules:
- Compile with the flags you ship (`-O2`), never `-O0`.
- Warm up. Repeat many iterations and report a median or minimum, not one run.
- Stop the optimiser from deleting your work: use the result, or `benchmark::DoNotOptimize(x)` in Google Benchmark.
- Beware frequency scaling, turbo and noisy neighbours: pin to a core (`taskset -c 2`), and check variance.
- Benchmark realistic data sizes (cache effects appear only past L1, L2 and L3 sizes) and realistic distributions.

**Profilers**
```bash
perf stat -e cycles,instructions,cache-misses,branch-misses ./app   # overall counters: IPC, miss rates
perf record -g ./app && perf report                                 # sampling profile with call graphs
valgrind --tool=cachegrind ./app                                    # simulated cache behaviour, per line
valgrind --tool=callgrind ./app && kcachegrind callgrind.out.*      # call-graph cost
heaptrack ./app                                                     # who allocates, how often
```
Compiler Explorer (godbolt.org) answers "what does this compile to?" in seconds. Use it
to check inlining, vectorisation and whether an abstraction really is zero-cost.

---

## 9. Compiler flags that matter

| Flag | Effect |
|---|---|
| `-O2` | the standard release level. `-O3` adds aggressive vectorisation and inlining, not always faster |
| `-march=native` / `-march=x86-64-v3` | use newer instruction sets (AVX2): faster, but the binary won't run on older CPUs |
| `-flto` | link-time optimisation: inline across TUs |
| `-fprofile-generate` / `-fprofile-use` | profile-guided optimisation: 10–30% on branchy code |
| `-g` | debug info. Doesn't slow the code, and keep it for release profiling |
| `-fno-omit-frame-pointer` | reliable stack traces in `perf` (the repo uses it) |
| `-fno-exceptions`, `-fno-rtti` | smaller binaries, and changes the language you're writing |
| `-D_GLIBCXX_ASSERTIONS` | cheap precondition checks in libstdc++ |
| `-Wall -Wextra -Wshadow -Wconversion -Wsign-conversion -Wnon-virtual-dtor -Wold-style-cast` | catch bugs at compile time |
| `-fsanitize=address,undefined` / `thread` | runtime UB and race detection (not together with thread) |
| `-ffast-math` | allows breaking IEEE float rules. Fast, and can change results: only on purpose |

---

## Warm-ups

- **W1. Watch UB get optimised.** On godbolt with `-O2`: `bool f(int x) { return x + 1 > x; }`, the `exists()` loop from §1, and the null-check example. Read the assembly. Add `-fwrapv` to the first and compare.
- **W2. Sanitiser tour.** Write one program per category (overflow, bad shift, misaligned load, OOB, use-after-free, data race) and read each report. Keep them as a personal cheat sheet next to `modules/06-debugging-lab`.
- **W3. Aliasing.** Write `float_bits(float)` three ways: pointer cast, `memcpy`, and `std::bit_cast` (`-std=c++20`). Compare the assembly: the legal versions compile to the same single instruction.
- **W4. Cache.** Sum a 4096×4096 matrix row-wise and column-wise (`-O2`) and time both. Then run `perf stat -e cache-misses` on each.
- **W5. Branches.** The sorted-versus-unsorted sum from §6 with 10M random bytes. Measure both, then the branchless version.
- **W6. Arena.** Fill a `std::pmr::vector<std::pmr::string>` of 100k short strings from a `monotonic_buffer_resource`, compare with the default allocator, and count `malloc` calls (`ltrace -c -e malloc`, or a replaced `operator new`).

<details><summary>W1 answers</summary>

`f` compiles to `mov eax, 1; ret`: signed overflow can't happen, so `x + 1 > x` is always true.
With `-fwrapv` overflow wraps, and the comparison is really emitted. The `exists` loop may reduce to
`return true` or keep its early exits, depending on the compiler version, which is a good demonstration of "no requirements".
The null check after the dereference is removed.
</details>

---

## Exercise game plan

### ex08_flat_hash_map (≈2 h)
1. Read §7 and the header comment. The members, `mix()` and `max_probe_length()` are provided.
2. `bucket()`: mix before masking. (`bits_are_mixed` fails until you do.)
3. `lookup()`: return `kNotFound` for an empty table. Probe: stop at `kEmpty`, skip `kDeleted`, compare at `kFull`.
4. `rehash(new_cap)`: swap fresh vectors in, then re-place every full slot of the old arrays with `occupy`.
5. `grow_if_needed()`: allocate lazily on the first insert. Rehash when `(size + tombstones + 1) / capacity > 3/4`, doubling only if the live elements fill more than half.
6. `find_or_prepare()` and `occupy()`, then `insert`, `operator[]` and `erase` (mark `kDeleted`, adjust the counters).
7. `reserve`, `clear`, `for_each`.
8. `make test EX=flat_hash`, then `make MODE=asan test EX=flat_hash`, then `make MODE=release test EX=flat_hash T=benchmark`, and explain the numbers.
9. Stretch: Robin Hood insertion (swap with richer entries), backward-shift deletion (no tombstones), or storing 7 bits of hash in the control byte to skip most key comparisons (the SwissTable trick).

---

## Interview questions

1. What's the difference between undefined, unspecified and implementation-defined behaviour?
2. Why can UB make code *before* the faulty line misbehave? Give an example of an optimisation that exploits UB.
3. List ten kinds of undefined behaviour.
4. What is the strict aliasing rule? How do you legally reinterpret the bytes of a `float`?
5. Why is `reinterpret_cast<Header*>(packet_bytes)` wrong even though it works on x86?
6. How do you handle endianness when parsing network packets?
7. Stack vs heap: costs and limits. Why do embedded systems avoid heap allocation after startup?
8. What is an arena allocator? How does `std::pmr` let standard containers use one?
9. What's the size and cost of `unique_ptr` versus `shared_ptr`? Why is copying a `shared_ptr` not free?
10. Exceptions vs error codes vs `std::expected`: trade-offs. What does "zero-cost exceptions" mean?
11. What does `noexcept` change, semantically and in performance?
12. AoS vs SoA: when and why?
13. What is false sharing, and how do you fix it?
14. Why does sorting data sometimes make a loop with an `if` faster?
15. What blocks inlining? Why does inlining matter so much?
16. How does `std::unordered_map` differ from an open-addressing hash map? Why is the standard one node-based?
17. What are tombstones, and why are they necessary with linear probing?
18. Why must a power-of-two hash table mix its hash values?
19. How do you write a trustworthy microbenchmark? What tools do you use to find a hot spot?
20. Which compiler flags would you use for a release build, a debug build and a CI sanitiser build?

**Now start coding:** `make test EX=ex08_flat_hash_map`.
