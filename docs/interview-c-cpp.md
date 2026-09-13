# C and C++ systems programming: interview notes

Format: **Q:** question → answer you should be able to give in ~60 seconds.
The exercise that drills it is in brackets.

## Memory model

**Q: Stack vs heap vs static storage?** Stack: automatic lifetime, LIFO, fast (pointer bump),
limited size (8 MB default main thread, often 2–8 MB for others, much smaller in kernel/RTOS).
Heap: `malloc`/`new`, lifetime you control, allocator overhead + fragmentation. Static/global:
`.data` (initialised), `.bss` (zero-initialised, takes no file space), `.rodata` (constants).
Code in `.text`. [01/ex04, 04/ex01]

**Q: What does `malloc` actually do?** Takes memory from a free list or arena. Small requests
come from brk/sbrk-grown heap arenas (per-thread arenas in glibc). Large ones (≥128 KB by
default) get a dedicated `mmap`. Each block has a header (size, flags). `free` coalesces
neighbours. Physical pages appear only on first touch (page fault).

**Q: Why pool allocators in networking code?** O(1) alloc/free with no locks per core, zero
fragmentation, predictable latency (no allocator slow path in the packet path), cache-hot
reuse (LIFO), and memory can be preallocated from hugepages / DMA-able regions. DPDK
`rte_mempool`, kernel slab/SLUB. [01/ex04]

**Q: Alignment and padding?** Each type has an alignment requirement. The compiler pads
struct members so each starts at a multiple of its alignment, and the struct size is a
multiple of its largest alignment. Order members largest-to-smallest to minimise padding.
`__attribute__((packed))` removes padding but makes unaligned access slow or illegal on some
CPUs. Never cast a packet buffer to a struct pointer on a strict-alignment arch; load fields
byte-wise. [01/ex01, 05/ex01]

**Q: Strict aliasing?** The compiler may assume pointers to different types don't alias
(except `char`/`unsigned char`/`std::byte`). Type-punning `uint32_t *p = (uint32_t*)float_ptr`
is UB. Use `memcpy` (optimised to a register move) or byte shifts. The kernel builds with
`-fno-strict-aliasing`.

**Q: Endianness, and how do you detect it?** Byte order of multi-byte integers. Network byte
order is big-endian. x86 and most ARM are little-endian. Detect it by reading the first byte
of `uint16_t x = 1` through `unsigned char*`. Use `htons/ntohl` or explicit shifts, never
struct overlays across hosts. [01/ex01]

## Undefined behaviour (know at least 8)

Signed overflow · shift by ≥ width or negative · out-of-bounds access (even reading) ·
use-after-free / double free · uninitialised read · null dereference · data race ·
strict-aliasing violation · modifying a string literal · missing return in a non-void function
(C++) · `memcpy` with overlapping regions · sequence-point violations like `i = i++`.

**Q: Why is UB dangerous and not just "implementation-defined"?** The optimiser assumes
it never happens. So `if (x + 1 < x)` is deleted, null checks after a dereference are
removed, and loops with signed induction variables are assumed not to wrap. Code "works" at
-O0 and breaks at -O2. [06/bug08]

## C specifics

**Q: `volatile`?** The value may change outside the compiler's view (MMIO register, signal
handler, `setjmp`), so every access must really read/write memory. It is **not** a
synchronisation primitive. [04/ex01, 04/ex03]

**Q: `static` meanings?** File-scope function/var → internal linkage. Local var → persists
across calls (stored in .data/.bss, not thread-safe). In C++ class → shared across instances.

**Q: `restrict`?** Promise that the pointer is the only way to access that object in the
scope. It enables vectorisation (`memcpy` has it, `memmove` doesn't).

**Q: `memcpy` vs `memmove`?** `memmove` handles overlap by choosing copy direction. [01/ex02]

**Q: How does `container_of` work?** `(type*)((char*)ptr - offsetof(type, member))`: step back
from a member pointer to the enclosing struct. It's the basis of intrusive data structures in
the kernel. [01/ex05]

**Q: Function pointers / callbacks, and a "vtable in C"?** A struct of function pointers
(`struct file_operations`, `struct net_device_ops`). That's how the kernel does polymorphism.

**Q: What is `errno` and its traps?** A thread-local error code, set only on failure and never
cleared on success. For calls where -1 is a valid result (`nice`, `strtol`), set `errno = 0`
before the call. [04/ex03]

## C++ object model

**Q: Rule of 0/3/5?** If you define any of destructor, copy ctor, copy assignment, move ctor,
move assignment, you probably need all five. Better: rule of 0, where members that manage
themselves (`unique_ptr`, `vector`) mean you define none. [02/ex01, 02/ex02]

**Q: What is RAII?** Tie a resource's lifetime to an object's scope. The destructor
releases it on every path, including exceptions. Examples: `lock_guard`, `unique_ptr`,
fstream, and an fd wrapper.

**Q: lvalue vs rvalue, `std::move`, `std::forward`?** An lvalue has identity (named). An
rvalue is a temporary. `std::move` is just a cast to rvalue reference; it moves nothing by
itself. `T&&` in a template is a *forwarding reference*; `std::forward<T>(x)` preserves the
original value category. [02/ex01 `make_unique_ptr`, 03/ex02 `submit`]

**Q: Why must move constructors be `noexcept`?** `std::vector` reallocation uses
`move_if_noexcept`: it copies elements if moving could throw, to keep the strong exception
guarantee. A non-noexcept move silently makes growth O(n) copies. [02/ex02]

**Q: Exception-safety guarantees?** No-throw · strong (commit-or-rollback) · basic (valid
but unspecified state, no leaks) · none. Copy-and-swap gives strong assignment. [02/ex02]

**Q: What does a constructor that throws leave behind?** The destructor does not run. Only
fully-constructed members and bases are destroyed. That's why each resource should be owned
by its own RAII member, or you delegate to another constructor first. [02/ex02 comment]

**Q: What does virtual dispatch cost?** Each object carries a vptr (8 bytes); each call is an
indirect call through the vtable, usually not inlinable, and a possible branch mispredict and
cache miss. Alternatives: CRTP (static polymorphism), `std::variant` + `std::visit`, or
templates. A base class needs a virtual destructor if you delete through a base pointer.

**Q: `unique_ptr` vs `shared_ptr` costs?** `unique_ptr` is zero-overhead (a pointer, plus a
deleter if it's stateful). `shared_ptr` is 2 pointers plus a heap control block with
**atomic** refcount ops on every copy. `make_shared` does one allocation instead of two.
`weak_ptr` breaks cycles. `lock()` is a CAS loop. [02/ex03]

**Q: Is `shared_ptr` thread-safe?** The refcount is. Concurrent reads and writes of the same
`shared_ptr` object are not (use a mutex or `std::atomic<std::shared_ptr>` in C++20). The
pointee has no protection at all.

**Q: Templates vs macros? What is SFINAE / concepts?** Templates are type-checked and
scoped. SFINAE removes overloads whose substitution fails. C++20 concepts express the same
constraints readably.

**Q: `constexpr`, `inline`, ODR?** `constexpr` can be evaluated at compile time. `inline`
means "may be defined in multiple TUs" (the ODR exemption), not "please inline".

**Q: `static_cast` / `reinterpret_cast` / `const_cast` / `dynamic_cast`?** Checked
conversions / bit reinterpretation / remove const / RTTI-checked downcast (cost: a string
compare or a hierarchy walk).

## Concurrency

**Q: Mutex vs spinlock vs atomic?** Mutex: sleeps when contended (futex syscall only on
contention), for longer sections. Spinlock: busy-waits, for very short sections, and required
in interrupt context in the kernel (you can't sleep there). Atomic: a single-word operation
(CAS/fetch_add) with no lock, but composing atomics doesn't give atomicity. [03/ex04]

**Q: Condition variable rules?** Always with a mutex and a predicate loop (`wait(lock, pred)`)
because of spurious wakeups and stolen wakeups. Change state under the lock, then notify.
Use `notify_all` for shutdown. [03/ex01]

**Q: Deadlock: conditions and prevention?** Coffman conditions: mutual exclusion, hold and
wait, no preemption, circular wait. Prevent by using a global lock order, `std::scoped_lock`
(lock-ordering avoidance), try-lock with backoff, or fewer locks. [06/bug07]

**Q: What are priority inversion and its fixes?** A low-priority task holds a lock a
high-priority task needs while a medium task preempts the low one. Fixes: priority
inheritance (`PTHREAD_PRIO_INHERIT`, the classic Mars Pathfinder story), priority ceiling.
Important on RTOSes.

**Q: What is false sharing?** Two cores writing different variables on the same 64-byte
cache line bounce that line between them. Fix: per-thread data, `alignas(64)` padding.
[03/ex03, 03/ex04, 07]

**Q: Lock-free vs wait-free? What is ABA?** Lock-free: some thread always makes progress.
Wait-free: every thread finishes in bounded steps. ABA: CAS sees A, but A→B→A happened in
between (a freed and reused node). Fixes: tagged pointers/generation counters, hazard
pointers, epoch-based reclamation/RCU. The SPSC ring avoids it: single writer per index.

**Q: What does `memory_order` mean?** A hint for the atomic operation's consistency needs.
The defaults (`seq_cons`) are always correct. `relaxed` is fine when there's a single writer
or ordering doesn't matter. On x86 the difference is mostly nil; it matters on weaker
memory models.

**Q: How do you design a thread pool?** A task queue (mutex + condvar), N workers, futures via
`packaged_task`, graceful shutdown (stop flag, notify_all, drain, join). Never hold the queue
lock while running a task. [03/ex02]

## Performance & memory optimisation

**Q: Typical latency numbers?** L1 ≈ 1 ns, L2 ≈ 4 ns, L3 ≈ 10–40 ns, DRAM ≈ 100 ns, syscall
≈ 100 ns–1 µs, context switch ≈ 1–5 µs, SSD read ≈ 20–100 µs, same-DC RTT ≈ 500 µs.

**Q: How do you make code cache-friendly?** Contiguous arrays, not linked structures.
Struct-of-arrays for hot fields. Hot/cold field splitting. Row-major loops. Batching (process
32 packets per call). Avoid pointer chasing. Prefetch. Hugepages to cut TLB misses. [06/perf09]

**Q: How do you find a performance problem?** Measure first: `perf top/record` (on real
Linux), `valgrind --tool=callgrind/cachegrind`, flame graphs. Then form a hypothesis, change
one thing, and measure again. Watch branch misses, cache misses and IPC (instructions per cycle).
