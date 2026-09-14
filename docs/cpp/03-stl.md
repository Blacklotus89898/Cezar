# C3: The STL, properly

**Prepares you for:** `ex04_lru_cache`, and every coding round you'll do in C++.
**Assumes:** [C1](01-foundations.md), [C2](02-object-model.md) §1–5.

Knowing that `std::map` exists isn't enough. Interviewers want to know *why* you picked a
container, what its operations cost **on real hardware**, when your iterators become
invalid, and whether you reach for an algorithm instead of a hand-written loop. This lesson turns
the STL from a list of names into a toolbox you can reason about.

**Contents**
1. [Complexity meets the memory hierarchy](#1-complexity-meets-the-memory-hierarchy)
2. [Sequence containers](#2-sequence-containers) → ex04
3. [Iterator invalidation: the complete table](#3-iterator-invalidation-the-complete-table) → ex04
4. [Associative containers: trees and hash tables](#4-associative-containers-trees-and-hash-tables) → ex04
5. [Adaptors, and choosing a container](#5-adaptors-and-choosing-a-container) → ex04
6. [Iterators and ranges](#6-iterators-and-ranges)
7. [Algorithms you should reach for](#7-algorithms-you-should-reach-for)
8. [Lambdas in depth](#8-lambdas-in-depth)
9. [Vocabulary types: pair, tuple, optional, variant, any](#9-vocabulary-types)
10. [Coding-round idioms in C++](#10-coding-round-idioms-in-c)
11. [Warm-ups](#warm-ups)
12. [Exercise game plan](#exercise-game-plan)
13. [Interview questions](#interview-questions)

---

## 1. Complexity meets the memory hierarchy

Big-O counts operations. Hardware charges very different prices for them:

| Operation | Rough cost |
|---|---|
| L1 cache read | ~1 ns |
| L2 cache read | ~4 ns |
| main memory read (cache miss) | ~100 ns |
| `malloc` + `free` of a small block | ~20–50 ns |
| mispredicted branch | ~5–15 ns |

A `std::list` traversal is O(n), and so is a `std::vector` traversal. But a list takes a cache miss per node,
while a vector's contiguous elements are streamed in by the hardware prefetcher. On real workloads
a vector is often **10–100x faster** to iterate, and inserting into the *middle* of a vector
(memmove of trivially copyable data) beats a list up to surprisingly large sizes, because *finding* the
list position is itself a pointer chase.

> **Default to `std::vector`.** Switch containers when you can name the operation that the
> vector makes too expensive, and ideally after measuring.

---

## 2. Sequence containers

### std::vector: contiguous, growable
```
┌─────────┬─────────┬─────────┐       heap
│ begin_  │ end_    │ cap_    │ ──▶  [e0][e1][e2][e3][ .. ][ .. ]
└─────────┴─────────┴─────────┘        size()=4      capacity()=6
```
- `push_back` is **amortised O(1)**: when full, allocate `capacity × growth` (2 in libstdc++ and libc++, 1.5 in MSVC), move elements over, free the old block. n pushes cost O(n) total.
- Reallocation **moves** elements only if the move constructor is `noexcept`. Otherwise it copies, to keep the strong exception guarantee (Lesson 02 §5).
- `reserve(n)` pre-allocates. `shrink_to_fit()` is a non-binding request.
- `emplace_back(args...)` constructs in place. `push_back(T(args...))` constructs a temporary and moves it. The difference matters for non-movable or expensive types, and `emplace_back` can call **explicit** constructors (which can surprise you: `v.emplace_back(1000)` on a `vector<vector<int>>` creates a 1000-element vector).
- `erase(it)` is O(n) (it shifts the tail). **Unordered erase trick:** `std::swap(v[i], v.back()); v.pop_back();` is O(1).
- **`std::vector<bool>` is not a container of `bool`.** It's a bitset with proxy references, so `bool &b = v[0];` doesn't compile and `auto x = v[0]` is a proxy. Use `vector<char>` or `std::bitset` when you need real elements.

### std::array<T, N>: a C array with value semantics
Fixed size, no heap, knows its `size()`, doesn't decay, copies and compares as a value. Use it for fixed tables, MAC addresses and small matrices.

### std::deque: a double-ended queue
A table of fixed-size chunks. It gives O(1) `push_front`/`push_back`, O(1) random access (two hops), and elements
**never move** on end insertion. It's worse locality than vector, and a larger minimum footprint (libstdc++
allocates a 512-byte chunk for even one element). Good for work queues and sliding windows.

### std::list and std::forward_list: node-based
One heap allocation per element, bidirectional (or singly linked) pointers.
- O(1) insert and erase **given an iterator**.
- Iterators and references stay valid forever, until *that* element is erased.
- **`splice`** moves nodes between or within lists in O(1) with no allocation, copy or invalidation. It's the whole reason ex04 uses a list.
- `list::sort()` exists because `std::sort` needs random access.

Use a list when you need stable iterators *and* O(1) removal from the middle. The LRU cache
is the textbook case, and intrusive lists (Lesson 01 ex05) are the embedded one.

---

## 3. Iterator invalidation: the complete table

"Invalidated" means using the iterator, reference or pointer is **undefined behaviour**.

| Container | Insert | Erase |
|---|---|---|
| `vector` | If it reallocates: **all** iterators and references. Otherwise: those at or after the insertion point (plus `end()`). | At or after the erased point (plus `end()`). |
| `deque` | At either end: **all iterators**, but references stay valid. In the middle: all iterators and references. | At either end: only the erased elements (and `end()` when erasing the last). In the middle: all. |
| `list`, `forward_list` | None. | Only the erased elements. |
| `map`, `set`, `multimap`, `multiset` | None. | Only the erased elements. |
| `unordered_map`, `unordered_set`, ... | If it rehashes: all **iterators**, but references and pointers stay valid. Otherwise: none. | Only the erased elements. |
| `string` | Like `vector`, plus any non-const member call may invalidate (historically, for COW). | Like `vector`. |

### The bugs this table prevents

```cpp
// 1. Erasing while iterating: use the iterator erase() returns
for (auto it = m.begin(); it != m.end(); ) {
    if (expired(it->second)) it = m.erase(it);    // map, list, unordered_map, vector
    else ++it;
}
// C++20: std::erase_if(m, [](auto &kv) { return expired(kv.second); });

// 2. Holding an element reference across push_back
auto &first = routes[0];
routes.push_back(r);            // may reallocate
first.metric = 10;              // UB. Use indexes, or reserve() first, or a node container

// 3. Range-for over a container you modify
for (auto &p : peers) if (p.dead) peers.push_back(replacement(p));   // UB
```

---

## 4. Associative containers: trees and hash tables

### std::map / std::set: balanced binary search trees (red-black)
- O(log n) find, insert and erase. **Ordered** iteration. Node-based, so stable references.
- `lower_bound(k)` gives the first element `>= k`, and `upper_bound(k)` the first `> k`. These are the reason to pick a map: range queries, "next larger key", time-ordered events.
- Key comparisons use `std::less<Key>`. A custom comparator **must be a strict weak ordering**: `<`-like, never `<=`. A `<=` comparator is UB and really does corrupt trees and crash `std::sort`.
- Transparent comparators (`std::map<std::string, int, std::less<>>`) let `find("literal")` skip constructing a `std::string`.

### std::unordered_map / std::unordered_set: hash tables
```
buckets: [0] → node → node
         [1] → ∅
         [2] → node
          ...
```
libstdc++ implements it as a singly linked list of all nodes, plus a bucket array pointing into it.
- Average O(1), worst case O(n) (all keys in one bucket: bad hash, or adversarial input).
- `load_factor() = size / bucket_count`. When it exceeds `max_load_factor()` (default 1.0), it **rehashes**: allocates a new bucket array and relinks every node. Nodes don't move, so references survive a rehash.
- `reserve(n)` sizes the buckets up front. Always do it when you know n.
- Unordered iteration order, and it can change on rehash.
- One allocation **per element**, and a cache miss or two per lookup. That's why "flat" hash maps (absl, boost, F14, and ex08) are 2–5x faster, at the price of reference stability.

**Custom keys**
```cpp
struct FlowKey { std::uint32_t src, dst; std::uint16_t sport, dport; std::uint8_t proto;
                 bool operator==(const FlowKey &) const = default; };  // C++20; write it out in C++17
struct FlowHash {
    std::size_t operator()(const FlowKey &k) const noexcept {
        std::size_t h = std::hash<std::uint32_t>{}(k.src);
        auto mix = [&h](std::size_t v) { h ^= v + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2); };  // boost::hash_combine
        mix(k.dst); mix(k.sport); mix(k.dport); mix(k.proto);
        return h;
    }
};
std::unordered_map<FlowKey, FlowStats, FlowHash> flows;
```
Requirements: equal keys **must** hash equal, and the hash must be deterministic. Keys must not be modified while in a container,
which is why the key part is `const` in `value_type` (`std::pair<const K, V>`).

### The API details people get wrong
```cpp
m[key];                      // INSERTS a value-initialised V if missing. Not usable on a const map
m.at(key);                   // throws std::out_of_range if missing
m.find(key) != m.end();      // lookup without insertion (C++20: m.contains(key))
m.insert({k, v});            // does NOT overwrite if k exists; returns pair<iterator, bool>
m.emplace(k, v);             // same, but may construct the node before discovering k exists
m.try_emplace(k, args...);   // C++17: constructs V only if k is absent. Best for expensive V
m.insert_or_assign(k, v);    // C++17: upsert, tells you which happened
auto node = m.extract(k);    // C++17: unlink a node (no dealloc), change its key, re-insert
```

### Ordered vs unordered vs sorted vector
| Need | Pick |
|---|---|
| lookup by key, nothing else | `unordered_map` (with `reserve`), or a flat hash map |
| ordered iteration, range queries, `lower_bound` | `map` |
| built once, queried many times | **sorted `vector`** + `std::lower_bound` (contiguous: fastest lookups) |
| < ~50 elements | a plain `vector` with linear search is often fastest |

---

## 5. Adaptors, and choosing a container

```cpp
std::stack<int> st;                // push/pop/top. Default underlying container: deque
std::queue<int> q;                 // push/pop/front/back. Default: deque
std::priority_queue<int> maxheap;  // top() is the LARGEST. Default: vector + std::less
std::priority_queue<int, std::vector<int>, std::greater<int>> minheap;   // top() is the smallest

// Custom priority: comparator returns true if a should come AFTER b (lower priority)
auto later = [](const Timer &a, const Timer &b) { return a.deadline > b.deadline; };
std::priority_queue<Timer, std::vector<Timer>, decltype(later)> timers(later);
```
`priority_queue` is a binary heap over a vector: O(log n) push/pop, O(1) top, and no decrease-key.
For Dijkstra, push duplicates and skip stale entries on pop.

### Decision guide
```
Need key → value?
├─ yes: need order / range queries?  ── yes → map            (or sorted vector if mostly read)
│                                    └─ no  → unordered_map  (or flat hash map for speed)
└─ no: need FIFO/LIFO/priority only? ── queue / stack / priority_queue
       need O(1) at both ends?       ── deque
       need stable iterators + O(1) middle removal given an iterator? ── list
       otherwise                      ── vector
```

### Composing containers: the LRU cache (ex04)
```
index_: unordered_map<K, list<pair<K,V>>::iterator>        items_: list<pair<K,V>>
   "ssh" ──────────────────────────────────────────────┐    MRU ─▶ [bgp,179] ⇄ [ssh,22] ⇄ [dns,53] ◀─ LRU
   "bgp" ─────────────────────────────────────┐        │              ▲           ▲
   "dns" ───────────────────────────────┐     └────────┼──────────────┘           │
                                        └──────────────┴──────────────────────────┘
get(k):  find in index_ (O(1)) → splice node to front (O(1), no invalidation) → return &value
put(k):  exists? assign + splice. New? emplace_front, index it, evict back() if over capacity
```
The design works *only* because list iterators survive `splice` and other elements' erasure.
Say that sentence in the interview.

---

## 6. Iterators and ranges

**Half-open ranges** `[begin, end)`: `end` is one past the last element. An empty range has `begin == end`,
and the size is `end - begin`. Every algorithm takes them.

| Category | Supports | Containers |
|---|---|---|
| input / output | single pass `++`, read or write | stream iterators |
| forward | multi-pass `++` | `forward_list`, `unordered_*` |
| bidirectional | `--` too | `list`, `map`, `set` |
| random access | `it + n`, `it[n]`, `<` | `deque` |
| contiguous (C++17 concept) | elements adjacent in memory | `vector`, `array`, `string` |

An algorithm's requirements follow from the category: `std::sort` needs random access, which is
why `std::sort(list.begin(), list.end())` doesn't compile.

```cpp
std::vector<int> v{5, 1, 4};
std::sort(v.rbegin(), v.rend());                      // reverse iterators: sorts descending
std::vector<int> out;
std::copy_if(v.begin(), v.end(), std::back_inserter(out), [](int x) { return x > 1; });  // inserter
auto it = std::find(v.begin(), v.end(), 4);
auto idx = std::distance(v.begin(), it);             // O(1) random access, O(n) otherwise
std::advance(it, 1); auto nx = std::next(it);        // generic movement
```

---

## 7. Algorithms you should reach for

An algorithm call names the intent ("partition", "find the first"). It's correct at the
edges, and often faster than a loop. Know these cold:

| Group | Algorithms |
|---|---|
| search | `find`, `find_if`, `any_of`, `all_of`, `none_of`, `count_if`, `search` |
| sorted ranges | `sort`, `stable_sort`, `lower_bound`, `upper_bound`, `equal_range`, `binary_search`, `merge`, `unique` |
| selection | `partial_sort` (top k in order), `nth_element` (k-th / median in O(n) average), `min_element`, `max_element`, `minmax_element` |
| modifying | `transform`, `fill`, `generate`, `reverse`, `rotate`, `shuffle`, `iota` |
| removing | `remove`, `remove_if` (then `erase`), C++20 `std::erase` / `std::erase_if` |
| partitioning | `partition`, `stable_partition`, `partition_point` |
| numeric (`<numeric>`) | `accumulate`, `reduce`, `inner_product`, `partial_sum`, `gcd`, `lcm` |

**Erase-remove idiom (pre-C++20):**
```cpp
v.erase(std::remove_if(v.begin(), v.end(), is_dead), v.end());
```
`remove_if` doesn't erase anything. It shifts the kept elements forward and returns the new logical end.
The tail holds valid but unspecified values. `erase` then chops it off. It's O(n) for the whole operation, versus O(n²) for erasing one at a time in a loop.

**Traps**
- `std::accumulate(v.begin(), v.end(), 0)` on `double`s truncates, because the result type is the type of the **init** value. Use `0.0`.
- `std::sort` isn't stable. `stable_sort` is (and may allocate).
- `binary_search` only answers yes or no. Use `lower_bound` to get the position.
- `std::unique` only removes *adjacent* duplicates, so sort first.
- Comparators must be strict weak orderings (§4).

---

## 8. Lambdas in depth

A lambda is syntax for an unnamed class with an `operator()`:
```cpp
int threshold = 10;
auto big = [threshold](int x) { return x > threshold; };
// is roughly:
class __Lambda {
    int threshold;                                     // captured BY VALUE: a copy, made at creation
public:
    __Lambda(int t) : threshold(t) {}
    bool operator()(int x) const { return x > threshold; }   // const by default
};
```

| Capture | Meaning |
|---|---|
| `[]` | nothing. Convertible to a plain function pointer (`+[](int){...}`) |
| `[x]` / `[&x]` | copy of x / reference to x |
| `[=]` / `[&]` | everything used, by copy / by reference |
| `[this]` | the `this` pointer (members accessed through it: **not a copy of the object**) |
| `[*this]` | a copy of the whole object (C++17) |
| `[p = std::move(ptr)]` | init-capture: move a `unique_ptr` in, or compute a value |

- **`mutable`** makes `operator()` non-const, so the lambda can modify its own copies.
- **Generic lambda:** `[](const auto &a, const auto &b) { return a < b; }` has a templated `operator()`.
- Every lambda has a **unique type**. Store one with `auto`, pass one with a template parameter, or erase its type with `std::function` (ex07).
- `sizeof(lambda)` is the size of its captures. A lambda that captures nothing is 1 byte.

**The dangling traps**
```cpp
std::function<int()> make_counter() {
    int count = 0;
    return [&count] { return ++count; };            // count dies at return: dangling
}

void Session::start() {
    timer_.async_wait([this](auto ec) { on_timeout(); });   // if Session is destroyed first: dangling this
    // fix: capture a shared_ptr/weak_ptr: [self = shared_from_this()] or [weak = weak_from_this()]
}

[=] { return member_; }   // captures `this`, not member_! (deprecated implicit this capture in C++20)
```

**Performance.** A lambda passed to a template (`std::sort(b, e, lambda)`) is fully inlined. That's why
`std::sort` beats C's `qsort` with a function pointer. Wrapped in `std::function` it becomes an indirect call, and
possibly a heap allocation.

---

## 9. Vocabulary types

```cpp
std::pair<std::string, int> p{"ssh", 22};          p.first; p.second;
auto t = std::make_tuple(1, 2.0, "x");              std::get<1>(t);
auto [a, b, c] = t;                                  // structured bindings
std::tie(x, y) = std::make_pair(1, 2);               // assign into existing variables
bool less = std::tie(l.a, l.b) < std::tie(r.a, r.b); // lexicographic compare in one line

std::optional<Route> best = lookup(ip);              // a value or nothing (ex06 builds it)
std::variant<int, std::string> v = 42;               // exactly one of several types (C2 §6)
if (auto *s = std::get_if<std::string>(&v)) {}       // checked access
std::any a = 3.14;                                   // any copyable type; std::any_cast. Rarely the right tool
```

**`std::optional` vs pointer vs exception vs error code** is a design question you'll get:
- "absent is normal" → `optional` (or `expected<T, E>` in C++23, C6);
- "absent means a bug" → `assert`, or a reference parameter so it can't be null;
- "the failure must propagate far and is rare" → exception.

---

## 10. Coding-round idioms in C++

```cpp
// Frequency count
std::unordered_map<int, int> freq; for (int x : nums) ++freq[x];

// Top-k frequent: min-heap of size k, O(n log k)
using P = std::pair<int, int>;                                   // (count, value)
std::priority_queue<P, std::vector<P>, std::greater<P>> heap;
for (auto [val, cnt] : freq) { heap.emplace(cnt, val); if (heap.size() > k) heap.pop(); }

// Sort by custom key, ties broken
std::sort(v.begin(), v.end(), [](const auto &a, const auto &b) {
    return std::tie(b.score, a.name) < std::tie(a.score, b.name);   // score desc, name asc
});

// Sliding window maximum: monotonic deque of indexes, O(n)
std::deque<int> dq;
for (int i = 0; i < n; ++i) {
    while (!dq.empty() && nums[dq.back()] <= nums[i]) dq.pop_back();
    dq.push_back(i);
    if (dq.front() <= i - k) dq.pop_front();
    if (i >= k - 1) out.push_back(nums[dq.front()]);
}

// Ordered set tricks: next greater key, erase by value
std::set<int> s{1, 5, 9};
auto it = s.upper_bound(5);            // 9
std::multiset<int> ms; ms.erase(ms.find(5));   // erase ONE copy; ms.erase(5) erases all

// Grid BFS
std::queue<std::pair<int, int>> q; q.emplace(sr, sc);
const int dr[] = {1, -1, 0, 0}, dc[] = {0, 0, 1, -1};

// Memo on pairs: encode the key, or use map<pair<int,int>, T> (std::hash<pair> doesn't exist)
std::unordered_map<long long, int> memo; auto key = (static_cast<long long>(i) << 32) | j;
```
Complexities to state out loud: `sort` O(n log n); heap operations O(log n); `unordered_map` average O(1);
`map` O(log n); `deque` end operations O(1).

---

## Warm-ups

- **W1. Measure the myth.** Fill a `std::vector<int>` and a `std::list<int>` with 1M random ints, sum each, and time both (`-O2`). Then insert 20k values at sorted positions into each (finding the position linearly). Explain the numbers.
- **W2. Invalidation, caught.** Write each bug from §3 and run it under `-fsanitize=address`. Also build with `-D_GLIBCXX_DEBUG` (libstdc++'s checked iterators) and compare the diagnostics.
- **W3. Word ladder of APIs.** For `std::map<std::string,int>`: insert with `operator[]`, `insert`, `emplace`, `try_emplace` and `insert_or_assign`. Show which overwrite, and which construct a value when the key exists (use a `Probe` value type).
- **W4. Algorithms only.** Without writing a raw loop: (a) remove all negative numbers from a vector, (b) find the median with `nth_element`, (c) check whether a sorted vector contains a value and find its index, (d) the 3 largest in order with `partial_sort`, (e) the running sum.
- **W5. Interval merge.** Given `vector<pair<int,int>>` intervals, merge the overlapping ones. Sort with a lambda, then a single pass.
- **W6. Min-heap of events.** A `priority_queue` of `{time, name}` that pops the earliest time first, with a custom comparator lambda.

<details><summary>W4 solution</summary>

```cpp
v.erase(std::remove_if(v.begin(), v.end(), [](int x) { return x < 0; }), v.end());   // (a)
auto mid = v.begin() + v.size() / 2; std::nth_element(v.begin(), mid, v.end()); int median = *mid;  // (b)
auto it = std::lower_bound(s.begin(), s.end(), x);
bool found = it != s.end() && *it == x; auto index = it - s.begin();                  // (c)
std::partial_sort(v.begin(), v.begin() + 3, v.end(), std::greater<>());              // (d)
std::partial_sum(v.begin(), v.end(), v.begin());                                     // (e)
```
</details>

<details><summary>W5 solution</summary>

```cpp
std::vector<std::pair<int, int>> merge(std::vector<std::pair<int, int>> iv) {
    std::sort(iv.begin(), iv.end());                         // pairs compare lexicographically
    std::vector<std::pair<int, int>> out;
    for (const auto &[s, e] : iv) {
        if (!out.empty() && s <= out.back().second) out.back().second = std::max(out.back().second, e);
        else out.emplace_back(s, e);
    }
    return out;
}
```
</details>

---

## Exercise game plan

### ex04_lru_cache (≈60 min)
1. Read the header comment and the diagram in §5. The members are already declared for you.
2. `get`: `index_.find` → `items_.splice(items_.begin(), items_, it->second)` → return `&it->second->second`.
3. `put`: handle capacity 0, then the existing-key path (assign **and** refresh), then the new-key path.
4. `evict_lru`: call `on_evict_` **before** destroying anything, then erase from `index_` using the key still alive in the node, and only then `pop_back()`.
5. `never_copies_values` fails? Look for a missing `std::move`, or a `V` taken by `const&`.
6. Stretch (interview follow-ups): make it thread-safe (one mutex; why is `get` not a reader?). Make `get` return `std::optional<V>` safely. Add a TTL.

---

## Interview questions

1. Why is `std::vector` usually the right default, even for insertions in the middle?
2. How does `vector::push_back` achieve amortised O(1)? What growth factors are used, and why not +1?
3. Why does `vector` reallocation copy instead of move if the move constructor isn't `noexcept`?
4. What is `vector<bool>`, and why is it a problem?
5. When would you choose `deque` over `vector`? `list` over `vector`?
6. Give the iterator invalidation rules for `vector`, `deque`, `list`, `map` and `unordered_map`.
7. How do you erase elements from a map while iterating? From a vector efficiently?
8. How is `std::map` implemented? `std::unordered_map`? What are their complexities, best and worst case?
9. What happens during an `unordered_map` rehash? What stays valid?
10. What must a custom hash and equality satisfy? Write a hash for a struct.
11. What's the difference between `operator[]`, `at`, `insert`, `emplace`, `try_emplace` and `insert_or_assign`?
12. Design an LRU cache with O(1) operations. Why does it need a linked list?
13. What is a strict weak ordering? What happens if your comparator uses `<=`?
14. Explain the erase-remove idiom.
15. `sort` vs `stable_sort` vs `partial_sort` vs `nth_element`?
16. How is a lambda implemented? What does capturing `this` capture?
17. Why is `std::sort` with a lambda faster than `qsort` with a function pointer?
18. How do you make a min-heap with `std::priority_queue`? A heap of custom objects?
19. When do you return `std::optional`, throw, or return an error code?
20. Iterator categories: which do `std::sort` and `std::lower_bound` require, and what happens with `std::list`?

**Now start coding:** `make test EX=ex04_lru_cache`.
