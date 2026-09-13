#include "strs.h"
#include "test.h"

TEST(memmove_non_overlapping)
{
    char src[] = "abcdef", dst[7] = {0};
    CHECK(my_memmove(dst, src, 7) == dst);
    CHECK_STREQ(dst, "abcdef");
}

TEST(memmove_overlap_forward)
{
    char buf[] = "0123456789";
    my_memmove(buf + 2, buf, 5); /* dst after src: must copy backwards */
    CHECK_STREQ(buf, "0101234789");
}

TEST(memmove_overlap_backward)
{
    char buf[] = "0123456789";
    my_memmove(buf, buf + 3, 5); /* dst before src: forward copy is safe */
    CHECK_STREQ(buf, "3456756789");
}

TEST(memmove_zero_length)
{
    char buf[] = "xy";
    my_memmove(buf, buf + 1, 0);
    CHECK_STREQ(buf, "xy");
}

TEST(strlcpy_fits)
{
    char dst[8];
    CHECK_EQ(my_strlcpy(dst, "hello", sizeof dst), 5);
    CHECK_STREQ(dst, "hello");
}

TEST(strlcpy_truncates_and_terminates)
{
    char dst[4];
    memset(dst, 'X', sizeof dst);
    CHECK_EQ(my_strlcpy(dst, "router", sizeof dst), 6); /* 6 >= 4 → truncated */
    CHECK_STREQ(dst, "rou");
}

TEST(strlcpy_size_zero_touches_nothing)
{
    char dst[2] = {'Q', 'Q'};
    CHECK_EQ(my_strlcpy(dst, "abc", 0), 3);
    CHECK_EQ(dst[0], 'Q');
}

TEST(parse_u32_valid)
{
    uint32_t v = 7;
    CHECK_EQ(parse_u32("0", &v), 0);
    CHECK_EQ(v, 0);
    CHECK_EQ(parse_u32("65535", &v), 0);
    CHECK_EQ(v, 65535);
    CHECK_EQ(parse_u32("4294967295", &v), 0);
    CHECK_EQ(v, 4294967295u);
}

TEST(parse_u32_invalid)
{
    uint32_t v = 7;
    CHECK_EQ(parse_u32("", &v), -1);
    CHECK_EQ(parse_u32("4294967296", &v), -1);
    CHECK_EQ(parse_u32("99999999999999999999999", &v), -1);
    CHECK_EQ(parse_u32("-1", &v), -1);
    CHECK_EQ(parse_u32(" 1", &v), -1);
    CHECK_EQ(parse_u32("12a", &v), -1);
    CHECK_EQ(v, 7); /* untouched on error */
}

TEST(parse_ipv4_valid)
{
    uint32_t a = 0;
    CHECK_EQ(parse_ipv4("10.0.0.1", &a), 0);
    CHECK_EQ(a, 0x0A000001u);
    CHECK_EQ(parse_ipv4("255.255.255.255", &a), 0);
    CHECK_EQ(a, 0xFFFFFFFFu);
    CHECK_EQ(parse_ipv4("0.0.0.0", &a), 0);
    CHECK_EQ(a, 0);
    CHECK_EQ(parse_ipv4("192.168.100.200", &a), 0);
    CHECK_EQ(a, 0xC0A864C8u);
}

TEST(parse_ipv4_invalid)
{
    uint32_t a = 0;
    const char *bad[] = {"", "1.2.3", "1.2.3.4.5", "256.0.0.1", "1..2.3", "1.2.3.4 ",
                         "01.2.3.4", "1.2.3.-4", "1.2.3.4.", ".1.2.3", "1.2.3.1000", "a.b.c.d"};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        if (parse_ipv4(bad[i], &a) != -1)
            T_FAIL_("parse_ipv4 accepted \"%s\"", bad[i]);
    }
}

TEST(format_ipv4_roundtrip)
{
    char buf[16];
    CHECK_STREQ(format_ipv4(0xC0A80001u, buf), "192.168.0.1");
    CHECK_STREQ(format_ipv4(0xFFFFFFFFu, buf), "255.255.255.255");
    uint32_t a;
    CHECK_EQ(parse_ipv4(format_ipv4(0x08080404u, buf), &a), 0);
    CHECK_EQ(a, 0x08080404u);
}
