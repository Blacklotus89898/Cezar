/*
 * ex01_bits — bit manipulation and byte order.
 *
 * Every packet header you will ever parse is big-endian ("network byte order")
 * while x86/ARM hosts are little-endian. Every hardware register is a bitfield.
 * Interviewers love these because the bugs are subtle: shifting a 32-bit value
 * by 32 is UNDEFINED BEHAVIOUR, `1 << 31` on a signed int is UB, and casting a
 * byte buffer to `uint32_t *` violates alignment and strict aliasing.
 *
 * Rules for this exercise: no __builtin_*, no htonl/ntohl, no memcpy for loads.
 */
#ifndef EX01_BITS_H
#define EX01_BITS_H

#include <stdint.h>
#include <stddef.h>

/* 1 if the host is little-endian, 0 if big-endian. Decide at runtime. */
int is_little_endian(void);

/* Reverse the byte order. */
uint16_t bswap16(uint16_t v);
uint32_t bswap32(uint32_t v);
uint64_t bswap64(uint64_t v);

/* Read/write big-endian integers from/to a byte buffer that may be unaligned. */
uint16_t load_be16(const uint8_t *p);
uint32_t load_be32(const uint8_t *p);
void store_be16(uint8_t *p, uint16_t v);
void store_be32(uint8_t *p, uint32_t v);

/* Number of set bits. Use Kernighan's trick (v &= v - 1) or the SWAR method. */
int popcount32(uint32_t v);

/* Count trailing zeros; return 32 when v == 0. */
int ctz32(uint32_t v);

/* True if v is a power of two (0 is not). */
int is_power_of_two(uint64_t v);

/* Smallest power of two >= v. next_pow2(0) == 1, next_pow2(5) == 8,
 * next_pow2(8) == 8. Inputs above 2^63 are out of contract. */
uint64_t next_pow2(uint64_t v);

/* Extract bits [hi..lo] (inclusive, 0 = LSB) of v, shifted down to bit 0.
 * 0 <= lo <= hi <= 31. get_bits(0xABCD1234, 15, 8) == 0x12. */
uint32_t get_bits(uint32_t v, unsigned hi, unsigned lo);

/* Return v with bits [hi..lo] replaced by the low bits of `field`
 * (excess bits of `field` are ignored). Classic register write. */
uint32_t set_bits(uint32_t v, unsigned hi, unsigned lo, uint32_t field);

/* IPv4 netmask for a prefix length, host byte order.
 * prefix_mask(0) == 0, prefix_mask(24) == 0xFFFFFF00, prefix_mask(32) == 0xFFFFFFFF.
 * Careful: x << 32 is undefined for 32-bit x. */
uint32_t prefix_mask(unsigned len);

#endif
