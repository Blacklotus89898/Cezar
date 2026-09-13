#include "bits.h"
#include "test.h"

TEST(endianness_matches_compiler)
{
#if __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    CHECK_EQ(is_little_endian(), 1);
#else
    CHECK_EQ(is_little_endian(), 0);
#endif
}

TEST(bswap)
{
    CHECK_EQ(bswap16(0x1234), 0x3412);
    CHECK_EQ(bswap16(0xFF00), 0x00FF);
    CHECK_EQ(bswap32(0x12345678u), 0x78563412u);
    CHECK_EQ(bswap32(0xFF000001u), 0x010000FFu);
    CHECK(bswap64(0x0102030405060708ull) == 0x0807060504030201ull);
    CHECK(bswap64(bswap64(0xDEADBEEFCAFEF00Dull)) == 0xDEADBEEFCAFEF00Dull);
}

TEST(load_store_big_endian)
{
    uint8_t buf[7] = {0};
    store_be32(buf + 1, 0xC0A80101u); /* 192.168.1.1, deliberately unaligned */
    CHECK_EQ(buf[0], 0);
    CHECK_EQ(buf[1], 0xC0);
    CHECK_EQ(buf[2], 0xA8);
    CHECK_EQ(buf[3], 0x01);
    CHECK_EQ(buf[4], 0x01);
    CHECK_EQ(load_be32(buf + 1), 0xC0A80101u);

    store_be16(buf + 5, 0x86DD); /* IPv6 EtherType */
    CHECK_EQ(buf[5], 0x86);
    CHECK_EQ(buf[6], 0xDD);
    CHECK_EQ(load_be16(buf + 5), 0x86DD);

    const uint8_t high[4] = {0xFF, 0xFF, 0xFF, 0xFE};
    CHECK_EQ(load_be32(high), 0xFFFFFFFEu);
}

TEST(popcount_and_ctz)
{
    CHECK_EQ(popcount32(0), 0);
    CHECK_EQ(popcount32(1), 1);
    CHECK_EQ(popcount32(0xFFFFFFFFu), 32);
    CHECK_EQ(popcount32(0xF0F0F0F0u), 16);
    CHECK_EQ(ctz32(0), 32);
    CHECK_EQ(ctz32(1), 0);
    CHECK_EQ(ctz32(0x80000000u), 31);
    CHECK_EQ(ctz32(0x00001000u), 12);
}

TEST(powers_of_two)
{
    CHECK_EQ(is_power_of_two(0), 0);
    CHECK_EQ(is_power_of_two(1), 1);
    CHECK_EQ(is_power_of_two(1024), 1);
    CHECK_EQ(is_power_of_two(1023), 0);
    CHECK_EQ(is_power_of_two(1ull << 63), 1);
    CHECK_EQ(next_pow2(0), 1);
    CHECK_EQ(next_pow2(1), 1);
    CHECK_EQ(next_pow2(5), 8);
    CHECK_EQ(next_pow2(8), 8);
    CHECK_EQ(next_pow2(1000), 1024);
    CHECK(next_pow2((1ull << 40) + 1) == (1ull << 41));
}

TEST(bitfields)
{
    CHECK_EQ(get_bits(0xABCD1234u, 15, 8), 0x12);
    CHECK_EQ(get_bits(0xABCD1234u, 31, 28), 0xA);
    CHECK_EQ(get_bits(0xABCD1234u, 0, 0), 0);
    CHECK_EQ(get_bits(0xABCD1234u, 31, 0), 0xABCD1234u);
    CHECK_EQ(set_bits(0x00000000u, 7, 4, 0xF), 0xF0);
    CHECK_EQ(set_bits(0xFFFFFFFFu, 7, 4, 0x0), 0xFFFFFF0Fu);
    CHECK_EQ(set_bits(0x12345678u, 15, 8, 0x1AB), 0x1234AB78u); /* excess ignored */
    CHECK_EQ(set_bits(0x12345678u, 31, 0, 0xCAFEBABEu), 0xCAFEBABEu);
}

TEST(prefix_masks)
{
    CHECK_EQ(prefix_mask(0), 0);
    CHECK_EQ(prefix_mask(1), 0x80000000u);
    CHECK_EQ(prefix_mask(8), 0xFF000000u);
    CHECK_EQ(prefix_mask(24), 0xFFFFFF00u);
    CHECK_EQ(prefix_mask(31), 0xFFFFFFFEu);
    CHECK_EQ(prefix_mask(32), 0xFFFFFFFFu);
}
