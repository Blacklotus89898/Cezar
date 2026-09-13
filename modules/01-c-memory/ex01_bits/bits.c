#include "bits.h"

int is_little_endian(void)
{
    const uint16_t probe = 1;
    /* Reading any object through an unsigned char lvalue is always allowed. */
    return *(const unsigned char *)&probe == 1;
}

uint16_t bswap16(uint16_t v)
{
    return (uint16_t)((v << 8) | (v >> 8)); /* v promotes to int; cast back */
}

uint32_t bswap32(uint32_t v)
{
    return ((v & 0x000000FFu) << 24) |
           ((v & 0x0000FF00u) << 8) |
           ((v & 0x00FF0000u) >> 8) |
           ((v & 0xFF000000u) >> 24);
}

uint64_t bswap64(uint64_t v)
{
    return ((uint64_t)bswap32((uint32_t)v) << 32) | bswap32((uint32_t)(v >> 32));
}

uint16_t load_be16(const uint8_t *p)
{
    return (uint16_t)(((unsigned)p[0] << 8) | p[1]);
}

uint32_t load_be32(const uint8_t *p)
{
    /* Cast BEFORE shifting: p[0] promotes to (signed) int, and 0x80 << 24
     * overflows int — undefined behaviour. */
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

void store_be16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)v;
}

void store_be32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

int popcount32(uint32_t v)
{
    int n = 0;
    while (v) {
        v &= v - 1; /* clears the lowest set bit */
        n++;
    }
    return n;
}

int ctz32(uint32_t v)
{
    if (v == 0)
        return 32;
    int n = 0;
    while (!(v & 1u)) {
        v >>= 1;
        n++;
    }
    return n;
}

int is_power_of_two(uint64_t v)
{
    return v != 0 && (v & (v - 1)) == 0;
}

uint64_t next_pow2(uint64_t v)
{
    if (v <= 1)
        return 1;
    v--; /* so exact powers of two map to themselves */
    v |= v >> 1;
    v |= v >> 2;
    v |= v >> 4;
    v |= v >> 8;
    v |= v >> 16;
    v |= v >> 32;
    return v + 1;
}

uint32_t get_bits(uint32_t v, unsigned hi, unsigned lo)
{
    unsigned width = hi - lo + 1;
    uint32_t mask = width >= 32 ? 0xFFFFFFFFu : ((1u << width) - 1u);
    return (v >> lo) & mask;
}

uint32_t set_bits(uint32_t v, unsigned hi, unsigned lo, uint32_t field)
{
    unsigned width = hi - lo + 1;
    uint32_t mask = (width >= 32 ? 0xFFFFFFFFu : ((1u << width) - 1u)) << lo;
    return (v & ~mask) | ((field << lo) & mask);
}

uint32_t prefix_mask(unsigned len)
{
    if (len == 0)
        return 0;
    return 0xFFFFFFFFu << (32 - len); /* shift count is 0..31 here */
}
