/*
 * ex01_packet — parse Ethernet / 802.1Q / IPv4 / TCP / UDP from raw bytes, and do
 * the checksum arithmetic a router does on every forwarded packet.
 *
 * Wire formats (all multi-byte fields BIG-endian):
 *
 *  Ethernet II  | dst mac 6 | src mac 6 | ethertype 2 |                 = 14 bytes
 *  802.1Q tag   inserted after src mac: | TPID 0x8100 | TCI 2 | then real ethertype
 *               TCI = PCP(3 bits) DEI(1) VID(12)
 *
 *  IPv4  0: ver(4)|ihl(4)  1: dscp(6)|ecn(2)  2-3: total length  4-5: id
 *        6-7: flags(3: reserved, DF, MF)|fragment offset(13, in 8-byte units)
 *        8: ttl  9: protocol (6 TCP, 17 UDP, 1 ICMP)  10-11: header checksum
 *        12-15: src  16-19: dst  [options up to ihl*4]
 *
 *  UDP   0-1 src port  2-3 dst port  4-5 length (header+data)  6-7 checksum
 *  TCP   0-1 src port  2-3 dst port  4-7 seq  8-11 ack
 *        12: data offset(4)|reserved(4)  13: flags (CWR ECE URG ACK PSH RST SYN FIN)
 *        14-15 window  16-17 checksum  18-19 urgent  [options up to doff*4]
 *
 * Internet checksum (RFC 1071): one's-complement of the one's-complement sum of
 * 16-bit words; an odd trailing byte is padded with zero. Verifying a header that
 * contains its checksum yields 0.
 *
 * Robustness is the point: every length field is attacker-controlled. Never read
 * past `len`, never trust total_length / ihl / data offset / udp length blindly.
 * Ethernet frames may carry trailing padding beyond the IPv4 total length.
 */
#ifndef EX01_PACKET_H
#define EX01_PACKET_H

#include <stddef.h>
#include <stdint.h>

enum pkt_status {
    PKT_OK = 0,
    PKT_TRUNCATED = -1,     /* a header or length field runs past the buffer */
    PKT_NOT_IPV4 = -2,      /* valid Ethernet, but not IPv4 (L2 fields are filled) */
    PKT_BAD_IP_HEADER = -3, /* version != 4, ihl < 5, total_length < ihl*4 */
    PKT_BAD_CHECKSUM = -4,  /* IPv4 header checksum wrong */
    PKT_BAD_L4_HEADER = -5  /* TCP data offset < 5, UDP length < 8, etc. */
};

#define TCP_FIN 0x01
#define TCP_SYN 0x02
#define TCP_RST 0x04
#define TCP_PSH 0x08
#define TCP_ACK 0x10

struct pkt_info {
    /* L2 */
    uint8_t dst_mac[6], src_mac[6];
    int has_vlan;
    uint16_t vlan_id;
    uint8_t vlan_pcp;
    uint16_t ethertype; /* after any VLAN tag */

    /* L3 (valid when status >= PKT_BAD_CHECKSUM... i.e. filled once the IP header parsed) */
    const uint8_t *l3;
    size_t l3_len;      /* = total_length (excludes Ethernet padding) */
    size_t ip_hdr_len;  /* ihl * 4 */
    uint8_t dscp, ttl, protocol;
    uint16_t ip_id;
    int dont_fragment, more_fragments;
    uint16_t frag_offset; /* in BYTES (field value * 8) */
    uint32_t src_ip, dst_ip; /* HOST byte order */

    /* L4 (only for first fragments: frag_offset == 0) */
    const uint8_t *l4;
    size_t l4_len;
    uint16_t src_port, dst_port;
    uint8_t tcp_flags;
    const uint8_t *payload;
    size_t payload_len;
};

/* One's-complement checksum of data[0..len). Returns the value to STORE in a
 * checksum field (already complemented), in host order. */
uint16_t inet_checksum(const uint8_t *data, size_t len);

/* Parse a frame. Zeroes *out, then fills as much as it can. */
enum pkt_status parse_packet(const uint8_t *frame, size_t len, struct pkt_info *out);

/* Verify the TCP or UDP checksum (IPv4 pseudo-header + L4 segment) of a packet that
 * parsed PKT_OK. Returns 1 valid, 0 invalid, -1 not applicable (not TCP/UDP or a
 * non-first fragment). A UDP checksum field of 0 means "not computed" → valid. */
int l4_checksum_valid(const struct pkt_info *p);

/* Router fast path on a writable IPv4 header: if TTL <= 1 return -1 (caller sends
 * ICMP Time Exceeded). Otherwise decrement TTL and update the header checksum
 * INCREMENTALLY per RFC 1624 (HC' = ~(~HC + ~m + m')) — do not recompute over the
 * header. Returns 0. */
int ipv4_decrement_ttl(uint8_t *ip_header);

#endif
