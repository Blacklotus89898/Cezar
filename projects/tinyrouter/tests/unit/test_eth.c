#include "../../src/net/eth.h"
#include "test.h"

static const uint8_t H1_MAC[6] = {0x02, 0x00, 0x00, 0x00, 0x01, 0x02};
static const uint8_t R1_MAC[6] = {0x02, 0x00, 0x00, 0x00, 0x01, 0x01};

/* 42-byte ARP request captured from the lab (h1 asking for its gateway). */
static const uint8_t ARP_REQ[42] = {
    0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x02, 0x00, 0x00, 0x00, 0x01, 0x02, 0x08, 0x06,
    0x00, 0x01, 0x08, 0x00, 0x06, 0x04, 0x00, 0x01,
    0x02, 0x00, 0x00, 0x00, 0x01, 0x02, 0x0a, 0x01, 0x00, 0x02,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0a, 0x01, 0x00, 0x01,
};

/* Ethernet + IPv4 + ICMP echo request header (h1 → h2, ttl 64, total length 84). */
static const uint8_t ICMP_ECHO[14 + 20 + 8] = {
    0x02, 0x00, 0x00, 0x00, 0x01, 0x01, 0x02, 0x00, 0x00, 0x00, 0x01, 0x02, 0x08, 0x00,
    0x45, 0x00, 0x00, 0x54, 0x12, 0x34, 0x40, 0x00, 0x40, 0x01, 0x00, 0x00,
    0x0a, 0x01, 0x00, 0x02, 0x0a, 0x02, 0x00, 0x02,
    0x08, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x01,
};

TEST(format_helpers)
{
    char m[18], ip[16];
    CHECK_STREQ(format_mac(H1_MAC, m), "02:00:00:00:01:02");
    CHECK_STREQ(format_ip(0x0A010002u, ip), "10.1.0.2");
}

TEST(arp_parse_request)
{
    struct arp_msg msg;
    CHECK_EQ(arp_parse(ARP_REQ + 14, 28, &msg), 0);
    CHECK_EQ(msg.op, ARP_OP_REQUEST);
    CHECK_MEMEQ(msg.sender_mac, H1_MAC, 6);
    CHECK_EQ(msg.sender_ip, 0x0A010002u);
    CHECK_EQ(msg.target_ip, 0x0A010001u);
}

TEST(arp_parse_rejects_bad_input)
{
    struct arp_msg msg;
    uint8_t bad[28];
    CHECK_EQ(arp_parse(ARP_REQ + 14, 27, &msg), -1); /* too short */
    memcpy(bad, ARP_REQ + 14, 28);
    bad[1] = 6; /* htype 6 (IEEE 802) */
    CHECK_EQ(arp_parse(bad, 28, &msg), -1);
    memcpy(bad, ARP_REQ + 14, 28);
    bad[5] = 16; /* plen 16 (IPv6-sized) */
    CHECK_EQ(arp_parse(bad, 28, &msg), -1);
    memcpy(bad, ARP_REQ + 14, 28);
    bad[7] = 9; /* op 9 */
    CHECK_EQ(arp_parse(bad, 28, &msg), -1);
}

TEST(arp_build_request_matches_capture)
{
    uint8_t frame[64];
    memset(frame, 0xEE, sizeof frame);
    CHECK_EQ(arp_build_request(frame, H1_MAC, 0x0A010002u, 0x0A010001u), 42);
    CHECK_MEMEQ(frame, ARP_REQ, 42);
    CHECK_EQ(frame[42], 0xEE); /* didn't write past the frame */
}

TEST(describe_arp)
{
    char out[160];
    eth_describe(ARP_REQ, sizeof ARP_REQ, out, sizeof out);
    CHECK_STREQ(out, "02:00:00:00:01:02 > ff:ff:ff:ff:ff:ff ARP request who-has 10.1.0.1 tell 10.1.0.2");

    uint8_t reply[42];
    memcpy(reply, R1_MAC, 6); /* not realistic addressing, just a reply body */
    memcpy(reply + 6, H1_MAC, 6);
    reply[12] = 0x08;
    reply[13] = 0x06;
    memcpy(reply + 14, ARP_REQ + 14, 28);
    reply[21] = ARP_OP_REPLY;
    eth_describe(reply, sizeof reply, out, sizeof out);
    CHECK_STREQ(out, "02:00:00:00:01:02 > 02:00:00:00:01:01 ARP reply 10.1.0.2 is-at 02:00:00:00:01:02");
}

TEST(describe_ipv4_icmp)
{
    char out[160];
    eth_describe(ICMP_ECHO, sizeof ICMP_ECHO, out, sizeof out);
    CHECK_STREQ(out, "02:00:00:00:01:02 > 02:00:00:00:01:01 IPv4 10.1.0.2 > 10.2.0.2 proto 1 ttl 64 len 84 icmp type 8 code 0");
}

TEST(describe_vlan_and_other)
{
    char out[160];
    uint8_t f[64] = {0};
    memcpy(f, R1_MAC, 6);
    memcpy(f + 6, H1_MAC, 6);
    f[12] = 0x81; f[13] = 0x00; f[14] = 0x00; f[15] = 0x64; /* VLAN 100 */
    f[16] = 0x86; f[17] = 0xdd;                             /* inner: IPv6 */
    eth_describe(f, 60, out, sizeof out);
    CHECK_STREQ(out, "02:00:00:00:01:02 > 02:00:00:00:01:01 vlan 100 ethertype 0x86dd len 60");
}

TEST(describe_malformed_and_truncated)
{
    char out[160];
    eth_describe(ARP_REQ, 10, out, sizeof out);
    CHECK_STREQ(out, "truncated");
    eth_describe(ARP_REQ, 30, out, sizeof out); /* ARP body cut short */
    CHECK_STREQ(out, "02:00:00:00:01:02 > ff:ff:ff:ff:ff:ff ARP malformed");
    uint8_t bad[sizeof ICMP_ECHO];
    memcpy(bad, ICMP_ECHO, sizeof bad);
    bad[14] = 0x43; /* ihl 3 */
    eth_describe(bad, sizeof bad, out, sizeof out);
    CHECK_STREQ(out, "02:00:00:00:01:02 > 02:00:00:00:01:01 IPv4 malformed");
    eth_describe(ICMP_ECHO, 14 + 19, out, sizeof out);
    CHECK_STREQ(out, "02:00:00:00:01:02 > 02:00:00:00:01:01 IPv4 malformed");
}

TEST(describe_never_overflows_small_buffers)
{
    char out[8];
    memset(out, 'X', sizeof out);
    eth_describe(ICMP_ECHO, sizeof ICMP_ECHO, out, sizeof out);
    CHECK(memchr(out, '\0', sizeof out) != NULL); /* NUL-terminated within 8 bytes; ASan checks the rest */
}
