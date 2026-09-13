#include "bits.h"

int is_little_endian(void)
{
    return 0; /* TODO */
}

uint16_t bswap16(uint16_t v)
{
    return v; /* TODO */
}

uint32_t bswap32(uint32_t v)
{
    return v; /* TODO */
}

uint64_t bswap64(uint64_t v)
{
    return v; /* TODO: hint — reuse bswap32 */
}

uint16_t load_be16(const uint8_t *p)
{
    return 0; /* TODO */
}

uint32_t load_be32(const uint8_t *p)
{
    return 0; /* TODO: watch out for int promotion when shifting p[0] << 24 */
}

void store_be16(uint8_t *p, uint16_t v)
{
    /* TODO */
}

void store_be32(uint8_t *p, uint32_t v)
{
    /* TODO */
}

int popcount32(uint32_t v)
{
    return 0; /* TODO */
}

int ctz32(uint32_t v)
{
    return 0; /* TODO */
}

int is_power_of_two(uint64_t v)
{
    return 0; /* TODO: one expression */
}

uint64_t next_pow2(uint64_t v)
{
    return 0; /* TODO: smear the high bit right, then +1 */
}

uint32_t get_bits(uint32_t v, unsigned hi, unsigned lo)
{
    return 0; /* TODO: beware width == 32 */
}

uint32_t set_bits(uint32_t v, unsigned hi, unsigned lo, uint32_t field)
{
    return v; /* TODO: clear the field, then OR in the new value */
}

uint32_t prefix_mask(unsigned len)
{
    return 0; /* TODO */
}
