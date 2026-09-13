# Lesson 01: C foundations & memory

**Prepares you for:** `modules/01-c-memory` (ex01_bits → ex05_list_lru)
**JD lines:** *"Strong proficiency in C … memory optimization"*

Embedded and networking code is C (or C-style C++) because you need to know **exactly
what every byte is doing**: where it lives, how big it is, who frees it. Interviewers
test this with: bit manipulation, pointer/array questions, "implement memmove", "design
a ring buffer", "write a memory pool", "what's wrong with this code".

**Contents**
1. [How a C program gets built](#1-how-a-c-program-gets-built)
2. [Integer types, and the traps inside them](#2-integer-types-and-the-traps-inside-them)
3. [Bits, masks and byte order](#3-bits-masks-and-byte-order) → ex01
4. [Pointers and arrays](#4-pointers-and-arrays)
5. [Strings in C](#5-strings-in-c) → ex02
6. [Where memory lives: stack, heap, static](#6-where-memory-lives-stack-heap-static)
7. [Structs, alignment and padding](#7-structs-alignment-and-padding)
8. [Ring buffers](#8-ring-buffers) → ex03
9. [Custom allocators: pool and arena](#9-custom-allocators-pool-and-arena) → ex04
10. [Intrusive lists, hash tables, LRU](#10-intrusive-lists-hash-tables-lru) → ex05
11. [Interview questions](#11-interview-questions)

---

## 1. How a C program gets built

```
 bits.c ──► preprocessor ──► compiler ──► bits.o ─┐
 (#include pastes headers,   (C → machine code    ├──► linker ──► run_tests (executable)
  #define substitutes text)   for ONE file)        │
 test_bits.c ──────────────────────────────► test_bits.o ─┘
```

- A **header** (`.h`) holds *declarations*: "a function `bswap16` exists and takes a `uint16_t`".
- A **source file** (`.c`) holds *definitions*: the actual code.
- Each `.c` is compiled **alone**. It only knows what its `#include`s told it.
- The **linker** connects calls in `test_bits.o` to the code in `bits.o`.

```c
/* bits.h */
#ifndef BITS_H          /* include guard: pasting twice would redefine things */
#define BITS_H
#include <stdint.h>
uint16_t bswap16(uint16_t v);     /* declaration (prototype) */
#endif

/* bits.c */
#include "bits.h"
uint16_t bswap16(uint16_t v) { /* definition */ }

static int helper(void) { ... }   /* static at file scope = private to this .c file */
```

Error types you'll see:
- `error: implicit declaration of function` means the compiler hasn't seen a declaration. You're missing an `#include`.
- `undefined reference to 'foo'` is a **linker** error: foo was declared, but no `.c` defines it.

In this repo, `make test EX=ex01_bits` compiles every `.c` in the exercise folder, links them, and runs the result.

---

## 2. Integer types, and the traps inside them

### Use fixed-width types for anything that touches bits
```c
#include <stdint.h>
uint8_t   u8  = 255;           /* exactly 8 bits,  0 .. 255            */
uint16_t  u16 = 65535;
uint32_t  u32 = 0xFFFFFFFFu;   /* 'u' suffix: the literal is unsigned  */
uint64_t  u64 = 1ull << 40;    /* 'ull': unsigned long long (64-bit)   */
int32_t   s32 = -1;            /* signed, two's complement             */
size_t    n   = sizeof(u32);   /* unsigned; the type of sizes & indexes. == 4 */
```
Plain `int` is at least 16 bits and usually 32; `long` is 32 bits on Windows and 64 on Linux. That's why systems code says `uint32_t`.

### Hex is how you read bits
One hex digit is exactly 4 bits, so `0xA5` = `1010 0101`. Learn this table cold:

```
0 0000   4 0100   8 1000   C 1100
1 0001   5 0101   9 1001   D 1101
2 0010   6 0110   A 1010   E 1110
3 0011   7 0111   B 1011   F 1111
```

### Trap 1: signed overflow is undefined behaviour (UB)
```c
uint8_t a = 255; a++;          /* fine: unsigned WRAPS to 0 (defined)            */
int32_t b = INT32_MAX; b++;    /* UB: the compiler may assume this never happens */
```
"Undefined" does **not** mean "wraps". It means the optimizer is allowed to delete your overflow check.

### Trap 2: integer promotion
Before arithmetic, anything smaller than `int` (like `uint8_t` and `uint16_t`) is converted to **`int`** (signed!).
```c
uint8_t hi = 0x80;
uint32_t bad  = hi << 24;             /* hi → int 128; 128 << 24 overflows int → UB */
uint32_t good = (uint32_t)hi << 24;   /* cast FIRST: shift happens in unsigned 32-bit */

uint16_t x = 0x1234;
uint16_t y = (uint16_t)(x << 8);      /* x<<8 is an int (0x123400); cast back to keep 16 bits */
```

### Trap 3: shift counts
`x << n` is UB if `n < 0` or `n >= width of x`. So `uint32_t << 32` is UB. On x86 it typically returns `x` unchanged, **not** 0.

### Trap 4: signed/unsigned comparisons
```c
int i = -1;
unsigned u = 1;
if (i < u) { ... }   /* FALSE! i converts to unsigned 0xFFFFFFFF. Compile with -Wall -Wextra. */
```

### Check yourself
1. What is `0x3C` in binary?
2. Is `(uint8_t)200 + (uint8_t)100` equal to 44 or 300? What is its type?
3. Why is `uint32_t m = 1 << 31;` suspicious, and how do you fix it?

<details><summary>Answers</summary>

1. `0011 1100`.
2. **300**, of type `int`. Both operands were promoted to `int` before adding. It only becomes 44 if you store it back into a `uint8_t`.
3. `1` is a signed `int`, so `1 << 31` shifts into the sign bit, which is UB in C (C++20 made it defined). Write `1u << 31`.
</details>

---

## 3. Bits, masks and byte order

### The operators
| Op | Name | Rule | Example |
|---|---|---|---|
| `&` | AND | 1 if both are 1 | `1100 & 1010 = 1000` |
| `\|` | OR | 1 if either is 1 | `1100 \| 1010 = 1110` |
| `^` | XOR | 1 if they differ | `1100 ^ 1010 = 0110` |
| `~` | NOT | flips every bit | `~0000 1111 = 1111 0000` |
| `<<` | left shift | multiply by 2ⁿ | `0011 << 2 = 1100` |
| `>>` | right shift | divide by 2ⁿ (unsigned) | `1100 >> 2 = 0011` |

### Four moves you'll use forever
```c
#define BIT(n) (1u << (n))
x & BIT(n)        /* test:   nonzero if bit n is set */
x |= BIT(n);      /* set    */
x &= ~BIT(n);     /* clear  */
x ^= BIT(n);      /* toggle */
```

### Masks for multi-bit fields
A mask of `w` ones is `(1u << w) - 1`:
```
w = 4:   1u << 4 = 0001 0000
         minus 1 = 0000 1111   ← 4 ones
```
**Extract** bits `hi..lo` (inclusive):
```
value:        1010 1011 1100 1101   (0xABCD)
want 11..4:        ^^^^ ^^^^
step 1  >> 4:      0000 1010 1011 1100
step 2  & 0xFF:    0000 0000 1011 1100  = 0xBC
```
```c
uint32_t width = hi - lo + 1;
uint32_t field = (value >> lo) & ((1u << width) - 1);   /* careful: width 32 → UB shift */
```
**Replace** a field (the classic "write a hardware register" operation):
1. Build the mask *in position*: `mask = ((1u << width) - 1) << lo`.
2. Clear the field: `value & ~mask`.
3. OR in the new bits, clipped to the field: `(new << lo) & mask`.

### Power-of-two tricks
```
v     = 0110 1000
v - 1 = 0110 0111      ← subtracting 1 flips the lowest set bit and every bit below it
v & (v-1) = 0110 0000  ← so this CLEARS the lowest set bit
```
- A power of two has exactly one bit set, so `v & (v - 1) == 0` (and `v != 0`).
- Popcount (Kernighan's trick): count how many times you can clear the lowest bit before reaching 0.
- `x % 16 == x & 15` for unsigned `x`. Ring buffers and hash tables use this everywhere.

### Byte order (endianness)
A `uint32_t` is 4 bytes in memory. Which byte goes first?
```
value 0x12345678       address:  [0]   [1]   [2]   [3]
big-endian    (network order):    12    34    56    78    ← most significant byte first
little-endian (x86, ARM):         78    56    34    12    ← least significant byte first
```
Every protocol header (Ethernet, IP, TCP) is **big-endian** on the wire. Your laptop is little-endian. If you read bytes from a packet naively, you get the wrong numbers.

**The safe way to read a big-endian `uint16_t` from a byte buffer.** It works on any host, with any alignment:
```c
uint16_t v = (uint16_t)((p[0] << 8) | p[1]);
```
**The unsafe way** you'll see in old code:
```c
uint16_t v = *(uint16_t *)p;   /* wrong byte order on x86, AND p may not be aligned (crash on some CPUs),
                                  AND violates strict aliasing */
```

### How to *see* bits while you learn
```c
#include <stdio.h>
#include <stdint.h>

static void print_bits(uint32_t v, int width) {
    for (int i = width - 1; i >= 0; i--) {
        putchar((v >> i) & 1 ? '1' : '0');
        if (i % 4 == 0 && i) putchar('_');
    }
    putchar('\n');
}

static void dump_bytes(const void *p, size_t n) {
    const unsigned char *b = p;               /* any object may be viewed as bytes */
    for (size_t i = 0; i < n; i++) printf("%02x ", b[i]);
    putchar('\n');
}

int main(void) {
    uint32_t x = 0x12345678;
    printf("0x%08x\n", x);          /* %08x: hex, zero-padded to 8 digits */
    print_bits(x, 32);
    dump_bytes(&x, sizeof x);       /* 78 56 34 12 on your laptop */
}
```
In gdb: `p/x v` prints hex, `p/t v` prints binary, and `x/4xb &v` shows 4 raw bytes.

### Warm-ups (in `~/play`)
- **W1.** Write `int bit_is_set(uint32_t x, unsigned n)` and `uint32_t toggle(uint32_t x, unsigned n)`.
- **W2.** Write `uint8_t high_nibble(uint8_t b)` (bits 7..4) and `uint8_t swap_nibbles(uint8_t b)` (`0xAB` → `0xBA`).
- **W3.** Write `uint16_t read_le16(const uint8_t *p)`, the **little**-endian read. (ex01 asks for big-endian: same idea, other order.)
- **W4.** Print `sizeof` of `char, short, int, long, long long, void*, size_t` on your machine.

<details><summary>Warm-up solutions</summary>

```c
int bit_is_set(uint32_t x, unsigned n) { return (x >> n) & 1u; }
uint32_t toggle(uint32_t x, unsigned n) { return x ^ (1u << n); }

uint8_t high_nibble(uint8_t b)  { return b >> 4; }
uint8_t swap_nibbles(uint8_t b) { return (uint8_t)((b << 4) | (b >> 4)); }  /* cast: b<<4 is an int */

uint16_t read_le16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }

printf("%zu %zu %zu %zu %zu %zu %zu\n", sizeof(char), sizeof(short), sizeof(int),
       sizeof(long), sizeof(long long), sizeof(void *), sizeof(size_t));
/* Linux x86-64: 1 2 4 8 8 8 8 */
```
</details>

### Game plan: ex01_bits
| Function | Key insight |
|---|---|
| `is_little_endian` | Put `1` in a `uint16_t`, look at byte 0 through `unsigned char *`. |
| `bswap16/32` | Extract each byte (shift + `& 0xFF`), shift it to its mirrored position, OR together. |
| `bswap64` | Two `bswap32`s and a swap of the halves. |
| `load_be16/32` | `p[0]` is the most significant. **Cast before shifting.** |
| `store_be16/32` | The reverse: `p[0] = v >> 24`, …, `p[3] = v`. |
| `popcount32` | `v &= v - 1` in a loop. |
| `ctz32` | Handle 0 first (return 32). Then shift right until bit 0 is set. |
| `is_power_of_two` | One expression. Remember 0. |
| `next_pow2` | Decrement, then "smear" the top bit into every lower bit with `v \|= v >> 1; v \|= v >> 2; …`, then add 1. |
| `get_bits / set_bits` | Section 3's recipes. **Special-case width 32.** |
| `prefix_mask(len)` | `len` leading ones. `len == 0` is the trap. |

---

## 4. Pointers and arrays

A pointer is a variable that holds a memory address. That's all.

```
   int x = 42;            int *p = &x;

   address 0x1000          address 0x2000
   ┌──────────┐            ┌──────────┐
 x │    42    │ ◄───────── │  0x1000  │ p
   └──────────┘            └──────────┘
```
```c
int x = 42;
int *p = &x;      /* & = "address of" */
*p = 7;           /* * = "the thing p points to" (dereference). x is now 7 */
int **pp = &p;    /* pointer to pointer: **pp == 7 */
int *nothing = NULL;   /* dereferencing NULL crashes (segfault) */
```

### Pointer arithmetic counts elements, not bytes
```c
uint32_t arr[4] = {10, 20, 30, 40};
uint32_t *p = arr;       /* an array name "decays" to &arr[0] */
p + 1                    /* points at arr[1]: 4 bytes further, because the element is 4 bytes */
*(p + 2) == p[2] == 30   /* p[i] is DEFINED as *(p + i) */
uint8_t *b = (uint8_t *)arr;
b + 1                    /* 1 byte further: now inside arr[0] */
```

### Arrays are not pointers
```c
uint32_t arr[4];
uint32_t *p = arr;
sizeof arr   /* 16: the whole array                 */
sizeof p     /* 8:  just a pointer                   */

void f(uint32_t a[]) { sizeof a; }   /* 8! array parameters ARE pointers. Always pass the length. */
```

### const tells the reader who may modify what
```c
const uint8_t *p;        /* can't modify the bytes through p (read-only view: parser input) */
uint8_t *const p2 = buf; /* p2 itself can't be re-pointed */
```
Read right to left: `const uint8_t *p` is "p is a pointer to uint8_t that is const".

### `void *` is a generic pointer
`malloc` returns `void *`. `memcpy` takes `void *`. You can't dereference or do arithmetic on it; convert it to a concrete type first:
```c
void *mem = malloc(64);
uint8_t *bytes = mem;        /* implicit in C (C++ requires a cast) */
```

### Check yourself
1. `int a[10]; int *p = a + 3;` What is `p - a`? What is `p[-1]`?
2. Why must `memcpy(dst, src, n)` take a length?
3. What's the difference between `const char *s` and `char *const s`?

<details><summary>Answers</summary>

1. `p - a == 3` (a count of elements, type `ptrdiff_t`). `p[-1]` is `a[2]`, which is legal because it's inside the array.
2. A pointer carries no size information. The function can't know how big the buffer is.
3. `const char *s`: can't modify the characters, but can point `s` elsewhere. `char *const s`: can modify the characters, but can't re-point `s`.
</details>

---

## 5. Strings in C

A C string is a `char` array ending with a **NUL byte** (`'\0'`, value 0). There is no length field.
```
char name[8] = "eth0";
index:  0    1    2    3    4    5    6    7
       'e'  't'  'h'  '0'  \0   ?    ?    ?
strlen(name) == 4;   sizeof(name) == 8
```
- `strlen` walks until it finds the NUL. No NUL means it reads past the end, which is a bug.
- Storing a string of length `n` needs **n + 1** bytes. Forgetting the +1 is the most common C bug, and it's in the debugging lab.
- `strcpy` has no size limit (dangerous). `strncpy` doesn't always NUL-terminate (a trap). `snprintf(buf, sizeof buf, "%s", src)` is safe. `strlcpy` (BSD) is what ex02 asks you to write.

### memcpy vs memmove: overlap
```
buf:  [A B C D E F G H]
memmove(buf + 2, buf, 5):  copy "ABCDE" to start at index 2

Copying FORWARD (i = 0, 1, 2 …):
  i=0: buf[2] = buf[0] → [A B A D E F G H]
  i=1: buf[3] = buf[1] → [A B A B E F G H]
  i=2: buf[4] = buf[2] → [A B A B A F G H]   ← buf[2] was already overwritten! corrupt
Copying BACKWARD (i = 4, 3, 2 …): reads each source byte before it's overwritten → [A B A B C D E H] ✓
```
The rule: if `dst` is after `src`, copy backward; otherwise copy forward. `memcpy` may assume no overlap. `memmove` must handle it.

### Parsing untrusted text strictly
Real-world CVEs come from lenient parsers. The parse pattern:
```c
unsigned long v = 0;
for (const char *s = input; *s; s++) {
    if (*s < '0' || *s > '9') return -1;         /* reject anything else */
    v = v * 10 + (unsigned)(*s - '0');            /* '7' - '0' == 7 */
    if (v > LIMIT) return -1;                     /* check EVERY step, before it can overflow */
}
```
(`strtol`/`atoi` exist, but `atoi` has no error reporting at all, and `strtol` needs care with `errno` and the end pointer.)

### Warm-ups
- **W5.** Write `size_t my_strlen(const char *s)`.
- **W6.** Write `void reverse_in_place(char *s)` ("abc" → "cba") using two indexes.
- **W7.** Write `int count_char(const char *s, char c)`.
- **W8.** Predict, then run: `char a[3] = "abc"; printf("%s\n", a);`. Why is it wrong? What does ASan say? (`-fsanitize=address`)

<details><summary>Warm-up solutions</summary>

```c
size_t my_strlen(const char *s) { size_t n = 0; while (s[n]) n++; return n; }

void reverse_in_place(char *s) {
    size_t n = my_strlen(s);
    if (n < 2) return;
    for (size_t i = 0, j = n - 1; i < j; i++, j--) { char t = s[i]; s[i] = s[j]; s[j] = t; }
}

int count_char(const char *s, char c) { int k = 0; for (; *s; s++) k += (*s == c); return k; }
```
W8: `"abc"` needs 4 bytes. With `a[3]` the NUL doesn't fit (C allows this silently; C++ rejects it), so `printf` reads past the array. ASan reports `stack-buffer-overflow`.
</details>

### Game plan: ex02_strings
- **`my_memmove`**: convert to `unsigned char *`. Handle `n == 0` and `dst == src`. Pick the direction by comparing addresses (cast to `uintptr_t`).
- **`my_strlcpy`**: find `strlen(src)` first (it's the return value). Copy `min(len, size - 1)` bytes, then write the NUL, but only if `size > 0`.
- **`parse_u32`**: reject an empty string. Accumulate in a `uint64_t` and check `> UINT32_MAX` every step. **Don't write `*out` on error.**
- **`parse_ipv4`**: a loop over 4 octets. Before octets 2–4, require a `'.'`. Count digits (1–3), check value ≤ 255, reject a leading `0` when there's more than one digit, and at the end require `'\0'`. Build with `addr = (addr << 8) | octet`.
- **`format_ipv4`**: `snprintf` with 4 `%u` and shifts.

---

## 6. Where memory lives: stack, heap, static

```
 high addresses
 ┌─────────────────────┐
 │ stack  ↓ grows down │  local variables, function args, return addresses. Automatic, fast, limited (~8 MB)
 │         …           │
 │ mmap regions        │  shared libraries, big malloc blocks, thread stacks
 │         …           │
 │ heap   ↑ grows up   │  malloc/free. You control the lifetime.
 ├─────────────────────┤
 │ .bss                │  globals/statics initialised to 0 (takes no space in the file)
 │ .data               │  globals/statics with initial values
 │ .rodata             │  string literals, const tables
 │ .text               │  your machine code
 └─────────────────────┘
 low addresses
```

```c
static int counter;          /* .bss: lives for the whole program */
const char *msg = "hi";      /* the "hi" bytes are in .rodata; modifying them crashes */

int *bad(void) {
    int local = 5;
    return &local;           /* BUG: local dies when the function returns (dangling pointer) */
}

int *good(void) {
    int *p = malloc(sizeof *p);   /* heap: survives until free */
    if (!p) return NULL;          /* malloc can fail */
    *p = 5;
    return p;                     /* the caller must free(p) */
}
```

### The malloc/free rules
1. Every `malloc` gets exactly **one** `free`. Missing it is a **leak**; doing it twice is a **double free**.
2. After `free(p)`, `p` is **dangling**. Using it is **use-after-free**. Setting `p = NULL` helps.
3. `malloc` memory is **uninitialised** garbage. `calloc` zeroes it.
4. `realloc(p, n)` may **move** the block. Every old pointer into it becomes invalid (debugging lab bug03).
5. Idiom: `T *p = malloc(sizeof *p);` stays correct even if you change the type of `p`.

### Why embedded and networking code avoids malloc in hot paths
- **Latency:** malloc sometimes takes a slow path (locks, `mmap` syscalls). A packet path can't have random 100 µs spikes.
- **Fragmentation:** after millions of variable-size alloc/free calls, there's free memory but no big-enough block. That's fatal on a router with months of uptime.
- **Determinism:** RTOSes and safety standards often ban dynamic allocation after init.

The answer is to preallocate: fixed-size **pools**, **arenas**, and **ring buffers** (sections 8 and 9).

---

## 7. Structs, alignment and padding

CPUs want types at addresses that are multiples of their size (their **alignment**). A `uint32_t` wants a multiple of 4; a `uint64_t` or pointer wants a multiple of 8. The compiler inserts **padding** to make that happen:

```c
struct bad  { uint8_t a; uint64_t b; uint8_t c; };   /* sizeof = 24 */
struct good { uint64_t b; uint8_t a; uint8_t c; };   /* sizeof = 16 */
```
```
bad:   [a][. . . . . . .][b b b b b b b b][c][. . . . . . .]    ← 14 bytes of padding
good:  [b b b b b b b b][a][c][. . . . . .]                      ← padded to a multiple of 8
```
- Order fields **largest to smallest** to reduce padding.
- `offsetof(struct bad, b)` gives 8, the byte offset of a member (from `<stddef.h>`).
- The struct's own alignment is the largest alignment among its members.
- `alignof(max_align_t)` (usually 16 on x86-64) is the alignment `malloc` guarantees, so every type fits.

### Rounding up to an alignment (you'll need this in ex04)
For a power-of-two alignment `a`:
```c
size_t align_up(size_t x, size_t a) { return (x + a - 1) & ~(a - 1); }
```
```
x = 13, a = 8:   13 + 7 = 20 = 0001 0100
                 ~(8-1)        = …1111 1000
                 20 & ~7       = 0001 0000 = 16 ✓
```

### Struct syntax you'll use
```c
struct iface { char name[16]; uint32_t mtu; };
struct iface e = {.name = "eth0", .mtu = 1500};   /* designated initializers */
struct iface *ep = &e;
ep->mtu = 9000;                                   /* -> is (*ep).mtu */
typedef struct iface iface_t;                     /* optional alias */
```

### Check yourself
1. `sizeof(struct { char c; int i; char d; })` on x86-64?
2. Why can't you `memcmp` two structs to compare them reliably?
3. `align_up(32, 16)`?

<details><summary>Answers</summary>

1. **12**: c at 0, 3 bytes of padding, i at 4..7, d at 8, then 3 bytes of tail padding.
2. Padding bytes have unspecified values, so two "equal" structs can differ in their padding.
3. **32**. It's already aligned, and `(32 + 15) & ~15 = 32`.
</details>

---

## 8. Ring buffers

A fixed-size FIFO that wraps around. It shows up as UART receive buffers, NIC descriptor rings, log buffers, and `kfifo` in the Linux kernel.

```
cap = 8                       tail (read here)      head (write here)
                                  ↓                     ↓
index:   0   1   2   3   4   5   6   7
       [ G | H |   |   |   |   | E | F ]     used = 4 (E F G H), wrapped around the end
```

### The design used in ex03 (same as kfifo)
- `cap` is a **power of two**, so the slot index is `counter & (cap - 1)` instead of `counter % cap`.
- `head` counts **total bytes ever written**; `tail` counts **total bytes ever read**. They are *never* wrapped back to zero.
- `used = head - tail`. This works even after `size_t` overflows, because unsigned subtraction wraps too.
- `avail = cap - used`.
- **Full** is `used == cap`. With this design you use **all** slots. The common "wrapped index" design must waste one slot to tell full from empty.

### Writing with at most two memcpy calls
```
write "XYZW" with head at slot 6, cap 8:

off   = head & (cap-1) = 6
first = min(n, cap - off) = min(4, 2) = 2     → memcpy(buf + 6, "XY", 2)
rest  = n - first = 2                          → memcpy(buf + 0, "ZW", 2)
head += 4
```
Reading is symmetric, using `tail`. **Peek** is a read that doesn't advance `tail`, so implement `read` as `peek` plus advance.

### Warm-up
- **W9.** On paper: `cap = 4`, with `head` and `tail` starting at 0. Write 3 bytes, read 2, write 3. What are `head`, `tail` and `used`? Which slots hold which bytes? (Label the bytes 1..6.)

<details><summary>Solution</summary>

Write 1,2,3 at counters 0,1,2 → slots 0,1,2, head = 3.
Read 2 → bytes 1 and 2 consumed, tail = 2.
Write 4,5,6: avail = 4 − (3 − 2) = 3, so all fit, at counters 3,4,5 → slots `3&3=3`, `4&3=0`, `5&3=1`. head = 6.
used = 6 − 2 = **4** (full). Buffer contents: `[5, 6, 3, 4]`.
Reading from tail = 2: slot 2 → 3, slot 3 → 4, slot 0 → 5, slot 1 → 6. FIFO order preserved ✓
</details>

### Game plan: ex03_ringbuf
1. `rb_init`: reject `cap == 0` and non-powers of two (`cap & (cap - 1)`).
2. `rb_used` and `rb_avail`: one line each.
3. `rb_write`: `n = min(len, avail)`, then compute `off` and `first`, do two `memcpy` calls, then `head += n`. `memcpy` with length 0 is fine.
4. `rb_peek`: the mirror image using `tail` and `used`.
5. `rb_read` = peek + `tail += n`. `rb_skip` = advance only.

---

## 9. Custom allocators: pool and arena

### Pool: fixed-size blocks with O(1) alloc and free
The trick is that **free blocks store the free list inside themselves**, so the pool needs no extra memory:

```
memory carved into 32-byte blocks:

 block0         block1         block2         block3
┌─────────────┬──────────────┬──────────────┬──────────────┐
│ next ───────┼─►next ───────┼─►next ───────┼─►NULL        │   all free
└─────────────┴──────────────┴──────────────┴──────────────┘
free_list = block0

alloc():  take block0; free_list = block0->next (block1)
free(b):  b->next = free_list; free_list = b          ← push on the front (LIFO: cache-hot reuse)
```
```c
/* Reading/writing the "next" pointer stored at the start of a block: */
void **blk = (void **)block_address;  /* treat the block's first 8 bytes as a void*  */
*blk = free_list;                     /* store next */
free_list = blk;
```
Details ex04 tests:
- A block must hold a pointer, so the minimum size is `sizeof(void *)`.
- Blocks must be aligned for any type, so round the size up to `alignof(max_align_t)`.
- The memory you're given may start at an odd address. **Skip ahead** to the first aligned address.
- `pool_owns(p)` means the pointer is inside the region **and** `(p - start) % block_size == 0`.

This design is used by the Linux slab allocator, DPDK `rte_mempool` (packet buffers), and RTOS memory partitions.

### Arena (bump allocator): ultra-fast, freed all at once
```
base                         used                        base+size
 ├──────────────────────────────┼──────────────────────────┤
 │ already handed out           │ free                     │

alloc(size, align):
   start = align_up(base + used, align)      ← align the ADDRESS, not the offset
   if start + size > base + size_total → return NULL (change nothing)
   used = (start - base) + size
reset(): used = 0                            ← frees everything instantly
mark/release: save `used`, restore it later  ← "free everything since the mark"
```
Arenas are used for per-packet or per-request scratch memory, parsers and compilers.

**Overflow-safe bounds check.** Never write `off + size > total`, because a huge `size` wraps around. Write `off > total || size > total - off` instead.

### Game plan: ex04_allocators
1. `pool_init`: compute the effective block size, skip leading bytes to alignment, compute `nblocks`, and link all blocks (easiest: loop from last to first, pushing each).
2. `pool_alloc` pops, `pool_free` pushes (NULL is a no-op). `pool_owns` does the range plus modulo check.
3. `arena_alloc`: align the absolute address, bounds-check without overflow, bump `used`.
4. `arena_release(mark)` sets `used = mark` (if it's valid). `arena_reset` sets `used = 0`.

---

## 10. Intrusive lists, hash tables, LRU

### Normal list vs intrusive list
```
Normal (like std::list):          Intrusive (Linux kernel style):
 node ─► [next|prev|data*]─► obj   obj { ...fields...; struct list_head link; }
 separate allocation per node      the link lives INSIDE your object
```
Why intrusive lists win in systems code: no extra allocation, one object can sit on several lists at once (`hash_link` and `lru_link`), and you can unlink in O(1) given just the object.

### Circular list with a sentinel head
```
empty:   head.next = &head, head.prev = &head

    ┌──────────────────────────────────────────┐
    ▼                                          │
  [head] ⇄ [A.link] ⇄ [B.link] ⇄ [C.link] ─────┘
```
Because of the sentinel, there are **no NULL checks** anywhere. Inserting between two known neighbours is 4 pointer assignments:
```
insert N between P and X:     N.prev = P;  N.next = X;  P.next = N;  X.prev = N;
delete N:                     N.prev->next = N.next;  N.next->prev = N.prev;
```
Always **draw the boxes and arrows** before you write pointer code. Interviewers expect you to.

### container_of: from the link back to your object
```c
struct route { uint32_t prefix; struct list_head link; };

struct list_head *l = /* pointer to some route's link */;
struct route *r = container_of(l, struct route, link);
/* = (struct route *)((char *)l - offsetof(struct route, link)) */
```
```
 struct route at 0x1000:   [prefix: 0x1000..0x1003][pad][link: 0x1008..0x1017]
 l = 0x1008;  offsetof(struct route, link) = 8;  0x1008 - 8 = 0x1000 ✓
```

### Hash table with chaining
```
buckets[8]:   [0] → (empty)
              [1] → entry(key=17) → entry(key=33)      ← collision chain
              [2] → entry(key=2)
index = hash(key) & (nbuckets - 1)                     ← power-of-two buckets again
```
A good hash mixes all input bits into the low bits (ex05 gives you one).

### LRU cache = hash table + recency list
- The **hash table** finds an entry by key in O(1).
- The **LRU list** keeps recency order: front = most recently used, back = least recently used.
- `get(key)`: look up in the hash; if found, **move to front**.
- `put(key, v)`: if present, update and move to front. Otherwise take a free entry, or if none are free, **evict the back** (unlink from both the hash chain and the LRU list), then fill it and insert it in both.

Every entry has two links (`hash_link` and `lru_link`), so it's on two lists at once. That's intrusive lists earning their keep.

### Game plan: ex05_list_lru
1. The list ops first: `list_add` and `list_add_tail` are both "insert between" (write that as a helper). `list_del` unlinks and re-inits. `list_move` = del + add. `list_count` walks.
2. `lru_init`: validate, init `lru`, `free` and every bucket, then put every entry on `free`.
3. Write a private `lru_find(c, key)` that walks one bucket with `list_for_each_entry`.
4. `lru_get` and `lru_put` as described above; don't forget the hit, miss and eviction counters.
5. `lru_erase`: unlink from the hash, move to `free`.

---

## 11. Interview questions
Answer each in under 60 seconds, out loud.

1. What's the difference between `memcpy` and `memmove`? Implement `memmove`.
2. How do you detect endianness at runtime? Why is network byte order big-endian?
3. Write an expression that checks whether `x` is a power of two.
4. Why is `1 << 31` dangerous? What about `x << 32` for a `uint32_t`?
5. `sizeof` of an array versus a pointer. Why must C functions take buffer lengths?
6. What happens when you `return` a pointer to a local variable?
7. What is struct padding? How do you minimise it? Why can't you `memcmp` structs?
8. Design a ring buffer. How do you tell full from empty? Why a power-of-two capacity?
9. Why would a router avoid `malloc` on the packet path? What do you use instead?
10. How does a pool allocator keep its free list without extra memory?
11. Explain `container_of`. Why does the Linux kernel use intrusive lists?
12. Design an LRU cache with O(1) get and put.
13. What is undefined behaviour? Give 4 examples. Why can it make code "work" at -O0 and fail at -O2?
14. `int i = -1; unsigned u = 1; i < u`: true or false? Why?

**Now start coding:** `make test EX=ex01_bits`. Each exercise folder's header file repeats the key points.
