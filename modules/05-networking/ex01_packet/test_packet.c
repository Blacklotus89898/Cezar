#include "packet.h"
#include "test.h"

/* ---- independent reference helpers used to BUILD test packets ---- */

static uint16_t ref_sum(uint32_t sum, const uint8_t *d, size_t n)
{
    for (size_t i = 0; i < n; i++)
        sum += (i % 2 == 0) ? (uint32_t)d[i] << 8 : d[i];
    while (sum >> 16)
        sum = (sum & 0xFFFF) + (sum >> 16);
    return (uint16_t)sum;
}

static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)(v >> 8); p[1] = (uint8_t)v; }
static void put32(uint8_t *p, uint32_t v) { put16(p, (uint16_t)(v >> 16)); put16(p + 2, (uint16_t)v); }

enum { UDP = 17, TCP = 6 };

/* Build Ethernet(+optional VLAN) + IPv4 + UDP/TCP with correct checksums.
 * Returns frame length. */
static size_t build(uint8_t *f, int vlan, uint8_t proto, const char *payload, int ip_opts_words)
{
    size_t plen = strlen(payload), off = 0;
    const uint8_t dst[6] = {0x00, 0x11, 0x22, 0x33, 0x44, 0x55};
    const uint8_t src[6] = {0x66, 0x77, 0x88, 0x99, 0xAA, 0xBB};
    memcpy(f, dst, 6);
    memcpy(f + 6, src, 6);
    off = 12;
    if (vlan) {
        put16(f + off, 0x8100);
        put16(f + off + 2, (5 << 13) | 100); /* PCP 5, VID 100 */
        off += 4;
    }
    put16(f + off, 0x0800);
    off += 2;

    uint8_t *ip = f + off;
    size_t ihl = 20 + 4 * (size_t)ip_opts_words;
    size_t l4h = proto == UDP ? 8 : 20;
    size_t total = ihl + l4h + plen;
    memset(ip, 0, ihl);
    ip[0] = (uint8_t)(0x40 | (ihl / 4));
    ip[1] = 46 << 2; /* DSCP EF */
    put16(ip + 2, (uint16_t)total);
    put16(ip + 4, 0xBEEF);
    put16(ip + 6, 0x4000); /* DF */
    ip[8] = 64;
    ip[9] = proto;
    put32(ip + 12, 0xC0A80001); /* 192.168.0.1 */
    put32(ip + 16, 0x0A000002); /* 10.0.0.2 */
    for (int w = 0; w < ip_opts_words; w++)
        ip[20 + 4 * w] = 1; /* NOP options */
    put16(ip + 10, (uint16_t)~ref_sum(0, ip, ihl));

    uint8_t *l4 = ip + ihl;
    memset(l4, 0, l4h);
    put16(l4, 40000);
    put16(l4 + 2, proto == UDP ? 53 : 179); /* DNS / BGP */
    if (proto == UDP) {
        put16(l4 + 4, (uint16_t)(8 + plen));
    } else {
        put32(l4 + 4, 1000);
        l4[12] = 5 << 4;
        l4[13] = TCP_SYN | TCP_ACK;
        put16(l4 + 14, 65535);
    }
    memcpy(l4 + l4h, payload, plen);
    uint32_t ps = 0xC0A8 + 0x0001 + 0x0A00 + 0x0002 + proto + (uint32_t)(l4h + plen);
    uint16_t c = (uint16_t)~ref_sum(ps, l4, l4h + plen);
    if (proto == UDP && c == 0)
        c = 0xFFFF;
    put16(l4 + (proto == UDP ? 6 : 16), c);
    return (size_t)(ip - f) + total;
}

TEST(checksum_known_vectors)
{
    /* RFC 1071 example bytes: sum = 0xDDF2, checksum = ~sum = 0x220D */
    const uint8_t rfc[] = {0x00, 0x01, 0xF2, 0x03, 0xF4, 0xF5, 0xF6, 0xF7};
    CHECK_EQ(inet_checksum(rfc, sizeof rfc), 0x220D);
    const uint8_t odd[] = {0x01, 0x02, 0x03}; /* 0x0102 + 0x0300 = 0x0402 */
    CHECK_EQ(inet_checksum(odd, 3), (uint16_t)~0x0402);
    const uint8_t carry[] = {0xFF, 0xFF, 0x00, 0x01}; /* 0xFFFF + 1 → folds to 0x0001 */
    CHECK_EQ(inet_checksum(carry, 4), 0xFFFE);
}

TEST(parse_udp)
{
    uint8_t f[256];
    size_t n = build(f, 0, UDP, "hello", 0);
    struct pkt_info p;
    CHECK_EQ(parse_packet(f, n, &p), PKT_OK);
    CHECK_EQ(p.src_mac[5], 0xBB);
    CHECK_EQ(p.dst_mac[0], 0x00);
    CHECK_EQ(p.has_vlan, 0);
    CHECK_EQ(p.ethertype, 0x0800);
    CHECK_EQ(p.ip_hdr_len, 20);
    CHECK_EQ(p.l3_len, 20 + 8 + 5);
    CHECK_EQ(p.dscp, 46);
    CHECK_EQ(p.ttl, 64);
    CHECK_EQ(p.protocol, UDP);
    CHECK_EQ(p.ip_id, 0xBEEF);
    CHECK_EQ(p.dont_fragment, 1);
    CHECK_EQ(p.more_fragments, 0);
    CHECK_EQ(p.src_ip, 0xC0A80001u);
    CHECK_EQ(p.dst_ip, 0x0A000002u);
    CHECK_EQ(p.src_port, 40000);
    CHECK_EQ(p.dst_port, 53);
    CHECK_EQ(p.payload_len, 5);
    CHECK(p.payload && memcmp(p.payload, "hello", 5) == 0);
    CHECK_EQ(l4_checksum_valid(&p), 1);
}

TEST(parse_tcp_with_vlan_and_ip_options)
{
    uint8_t f[256];
    size_t n = build(f, 1, TCP, "OPEN", 2);
    struct pkt_info p;
    CHECK_EQ(parse_packet(f, n, &p), PKT_OK);
    CHECK_EQ(p.has_vlan, 1);
    CHECK_EQ(p.vlan_id, 100);
    CHECK_EQ(p.vlan_pcp, 5);
    CHECK_EQ(p.ip_hdr_len, 28);
    CHECK_EQ(p.dst_port, 179);
    CHECK_EQ(p.tcp_flags, TCP_SYN | TCP_ACK);
    CHECK_EQ(p.payload_len, 4);
    CHECK(p.payload && memcmp(p.payload, "OPEN", 4) == 0);
    CHECK_EQ(l4_checksum_valid(&p), 1);
}

TEST(ethernet_padding_is_ignored)
{
    uint8_t f[256];
    size_t n = build(f, 0, UDP, "x", 0);
    memset(f + n, 0xEE, 20); /* minimum frame padding */
    struct pkt_info p;
    CHECK_EQ(parse_packet(f, n + 20, &p), PKT_OK);
    CHECK_EQ(p.payload_len, 1);
    CHECK_EQ(p.l3_len, 29);
    CHECK_EQ(l4_checksum_valid(&p), 1);
}

TEST(non_ipv4)
{
    uint8_t f[64] = {0};
    put16(f + 12, 0x86DD); /* IPv6 */
    struct pkt_info p;
    CHECK_EQ(parse_packet(f, 60, &p), PKT_NOT_IPV4);
    CHECK_EQ(p.ethertype, 0x86DD);
    put16(f + 12, 0x0806); /* ARP */
    CHECK_EQ(parse_packet(f, 60, &p), PKT_NOT_IPV4);
}

TEST(every_truncation_is_detected)
{
    uint8_t f[256];
    size_t n = build(f, 1, TCP, "payload", 1);
    struct pkt_info p;
    for (size_t cut = 0; cut < n; cut++) {
        enum pkt_status st = parse_packet(f, cut, &p);
        if (st == PKT_OK)
            T_FAIL_("accepted a frame truncated to %zu of %zu bytes", cut, n);
    }
    CHECK_EQ(parse_packet(f, n, &p), PKT_OK);
}

TEST(malformed_headers)
{
    uint8_t f[256], g[256];
    size_t n = build(f, 0, UDP, "abc", 0);
    struct pkt_info p;
    uint8_t *ip = g + 14;

    memcpy(g, f, n);
    ip[0] = 0x65; /* version 6 */
    CHECK_EQ(parse_packet(g, n, &p), PKT_BAD_IP_HEADER);

    memcpy(g, f, n);
    ip[0] = 0x44; /* ihl 4 → 16 bytes */
    CHECK_EQ(parse_packet(g, n, &p), PKT_BAD_IP_HEADER);

    memcpy(g, f, n);
    put16(ip + 2, 10); /* total length < header */
    CHECK_EQ(parse_packet(g, n, &p), PKT_BAD_IP_HEADER);

    memcpy(g, f, n);
    put16(ip + 2, 1500); /* claims more than we have */
    CHECK_EQ(parse_packet(g, n, &p), PKT_TRUNCATED);

    memcpy(g, f, n);
    ip[8] = 63; /* change TTL without fixing checksum */
    CHECK_EQ(parse_packet(g, n, &p), PKT_BAD_CHECKSUM);

    memcpy(g, f, n);
    put16(ip + 20 + 4, 7); /* UDP length < 8 */
    CHECK_EQ(parse_packet(g, n, &p), PKT_BAD_L4_HEADER);

    memcpy(g, f, n);
    ip[20 + 8] ^= 0xFF; /* corrupt payload byte */
    CHECK_EQ(parse_packet(g, n, &p), PKT_OK);
    CHECK_EQ(l4_checksum_valid(&p), 0);
}

TEST(fragments_skip_l4)
{
    uint8_t f[256];
    size_t n = build(f, 0, UDP, "fragmentdata", 0);
    uint8_t *ip = f + 14;
    put16(ip + 6, 0x2000 | 185); /* MF set, offset 185*8 = 1480 */
    put16(ip + 10, 0);
    put16(ip + 10, (uint16_t)~ref_sum(0, ip, 20));
    struct pkt_info p;
    CHECK_EQ(parse_packet(f, n, &p), PKT_OK);
    CHECK_EQ(p.more_fragments, 1);
    CHECK_EQ(p.frag_offset, 1480);
    CHECK_EQ(p.src_port, 0);
    CHECK_EQ(p.payload_len, 8 + 12);
    CHECK_EQ(l4_checksum_valid(&p), -1);
}

TEST(ttl_decrement_incremental_checksum)
{
    uint8_t f[256];
    size_t n = build(f, 0, TCP, "", 3);
    uint8_t *ip = f + 14;
    for (int hop = 0; hop < 63; hop++) {
        CHECK_EQ(ipv4_decrement_ttl(ip), 0);
        CHECK_EQ(ref_sum(0, ip, 32), 0xFFFF); /* header still verifies */
    }
    CHECK_EQ(ip[8], 1);
    CHECK_EQ(ipv4_decrement_ttl(ip), -1);
    CHECK_EQ(ip[8], 1); /* unchanged when expired */
    struct pkt_info p;
    CHECK_EQ(parse_packet(f, n, &p), PKT_OK);
}

TEST(fuzz_never_reads_out_of_bounds)
{
    /* Run under MODE=asan: any out-of-bounds read aborts the test binary. */
    uint8_t base[256], f[256];
    size_t n = build(base, 1, TCP, "fuzzing-the-parser", 2);
    uint32_t x = 0x9E3779B9u;
    struct pkt_info p;
    int ok = 0;
    for (int iter = 0; iter < 200000; iter++) {
        memcpy(f, base, n);
        int flips = 1 + iter % 4;
        for (int k = 0; k < flips; k++) {
            x ^= x << 13; x ^= x >> 17; x ^= x << 5;
            f[x % n] = (uint8_t)(x >> 8);
        }
        size_t len = (x >> 20) % (n + 1);
        uint8_t *heap = malloc(len ? len : 1); /* exact-size heap buffer so ASan sees overreads */
        memcpy(heap, f, len);
        if (parse_packet(heap, len, &p) == PKT_OK) {
            ok++;
            CHECK(p.l3 >= heap && p.l3 + p.l3_len <= heap + len);
            CHECK(p.payload >= heap && p.payload + p.payload_len <= heap + len);
            l4_checksum_valid(&p);
        }
        free(heap);
    }
    printf("    %d mutated frames parsed OK\n", ok);
}
