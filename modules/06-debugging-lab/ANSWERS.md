# Module 06 — Answers

(Only on the `solutions` branch. `git diff main solutions -- modules/06-debugging-lab` shows every fix.)

**bug01_crash** — `iface_find("Gi0/0/7")` returns NULL for a non-existent interface and
`set_mtu` dereferences it. In gdb: `run` → SIGSEGV in `set_mtu`; `bt` shows
`main → apply_config → set_mtu`; `p i` → `(struct iface *) 0x0`; `p name` → `"Gi0/0/7"`.
Fix: check for NULL and report an error. Lesson: every lookup that can miss must be
checked at the call site; a core file gives you the same `bt` post-mortem.

**bug02_heap_overflow** — two bugs. (1) `malloc(strlen(host) + 1 + strlen(port))`
forgets the NUL terminator → `strcat` writes one byte past the block. (2)
`normalise` loops `i <= strlen(s)` — touches the terminator (harmless read) but also
calls `strlen` O(n) times (O(n²)). ASan: `heap-buffer-overflow ... 0 bytes to the right
of N-byte region`, with the allocation stack pointing at `make_peer_label`. Without
tools it "works" because malloc rounds up block sizes — exactly why these bugs ship.

**bug03_use_after_free** — `def` points into `t.routes`; when `realloc` grows the array it
may move it and free the old block, so `def->hits++` writes freed memory. ASan shows
WRITE in `main`, freed by `realloc` in `table_add`, allocated by the previous
`realloc`. Same bug class as holding a `std::vector` iterator/reference across
`push_back`. Fix: re-derive the pointer, store an index, or use stable storage.

**bug04_leaks** — `parse_rule` returns NULL on malformed lines without freeing `r`
(memory leak: valgrind "definitely lost: 150 blocks"); `load_checksum_file` returns on
`n <= 0` without `close(fd)` (fd leak: `--track-fds=yes` lists 50 open fds). LSan finds
the first, not the second. In C, prefer a single cleanup path (`goto out;`); in C++,
RAII (`std::unique_ptr`, an fd wrapper) makes both impossible.

**bug05_uninit** — `read_link` never sets `oper_up`/`speed_mbps` for admin-down links, so
`report` branches on stack garbage. Valgrind: "Conditional jump or move depends on
uninitialised value(s)" at `report`, and `--track-origins=yes` points to the stack
allocation in `main`. ASan does not track initialisation — that's MSan's job. Fix:
zero-initialise (`memset`, `= {0}`) and set every field on every path.

**bug06_data_race** — (1) `rx_packets++` on a plain `long` from 4 threads is a
load-add-store race → lost updates (total < 800000). Fix: `std::atomic<long>` (or
per-thread counters merged later — faster, no cache-line ping-pong). (2)
`events.push_back` concurrently can reallocate while another thread writes → heap
corruption/crash. Fix: mutex. TSan reports both with the two conflicting stacks.

**bug07_deadlock** — thread 1 locks red→blue, thread 2 locks blue→red: ABBA lock-order
inversion. `thread apply all bt` shows both threads in `__lll_lock_wait` inside
`move_route`, each holding the lock the other wants. Fix: acquire both atomically with
`std::scoped_lock(a, b)` (uses `std::lock`'s deadlock-avoidance), or impose a global
order (e.g. by address or VRF id). TSan flags the inversion even on runs that finish.

**bug08_undefined_behavior** — (1) `counter + 1 < counter` relies on signed overflow,
which is UB, so gcc at -O2 folds it to `0`; UBSan: "signed integer overflow". Test before
adding (`counter == INT_MAX`) or use unsigned / `__builtin_add_overflow`. (2)
`0xFFFFFFFF << 32` is UB (x86 masks the count to 0 → returns 0xFFFFFFFF, not 0); UBSan:
"shift exponent 32 is too large". (3) `i <= 5` reads `codes[5]` out of bounds; UBSan
"index 5 out of bounds" / ASan "global-buffer-overflow".

**perf09_cache** — (1) C arrays are row-major; column-major traversal strides N elements
per step, defeating the hardware prefetcher and missing the cache every access. (2) SoA
reads 8 bytes per flow instead of a 64-byte record: ~8× fewer cache lines touched and
vectorisable; cachegrind shows the LL (last-level) miss count drop accordingly. (3) The
list's nodes are scattered, so every hop is a likely cache miss (≈100 ns) plus a pointer
chase the CPU can't prefetch or vectorise; the array is sequential. This is why packet
processing uses arrays, pools, and batches.
