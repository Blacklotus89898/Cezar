/*
 * eth: Ethernet/ARP/IPv4 helpers for tinyrouter (Milestone M1; grows in M2–M4).
 *
 * Wire formats (all big-endian):
 *   Ethernet: dst MAC (6) | src MAC (6) | ethertype (2)          [| 802.1Q: 0x8100 | TCI (2) | ethertype (2)]
 *   ARP (ethertype 0x0806), 28 bytes for IPv4 over Ethernet:
 *     htype=1 (2) | ptype=0x0800 (2) | hlen=6 (1) | plen=4 (1) | oper (2): 1 request, 2 reply
 *     sender MAC (6) | sender IP (4) | target MAC (6) | target IP (4)
 *   IPv4 (ethertype 0x0800): see modules/05-networking/ex01_packet/packet.h in this repo
 *
 * You already wrote most of this logic in the course (05/ex01). Reuse your code and
 * understanding, but write it again here, cleanly, as part of the router.
 */
#ifndef TR_ETH_H
#define TR_ETH_H

#include <stddef.h>
#include <stdint.h>

#define ETH_HDR_LEN 14
#define ARP_LEN 28
#define ETHERTYPE_IPV4 0x0800
#define ETHERTYPE_ARP 0x0806
#define ETHERTYPE_VLAN 0x8100
#define ARP_OP_REQUEST 1
#define ARP_OP_REPLY 2

extern const uint8_t MAC_BROADCAST[6];

/* "02:00:00:00:01:02" into buf (needs >= 18 bytes). Returns buf. */
char *format_mac(const uint8_t mac[6], char *buf);

/* Dotted quad of a HOST-order address into buf (needs >= 16 bytes). Returns buf. */
char *format_ip(uint32_t ip, char *buf);

struct arp_msg {
    uint16_t op;
    uint8_t sender_mac[6];
    uint32_t sender_ip; /* host order */
    uint8_t target_mac[6];
    uint32_t target_ip; /* host order */
};

/* Parse the ARP body (after the Ethernet header). Accept only htype 1, ptype 0x0800,
 * hlen 6, plen 4, op 1 or 2. Returns 0 on success, -1 if malformed or too short. */
int arp_parse(const uint8_t *p, size_t len, struct arp_msg *out);

/* Write a complete broadcast ARP request frame "who-has target_ip tell src_ip" into frame
 * (needs >= 42 bytes): Ethernet dst ff:ff:ff:ff:ff:ff, src src_mac, type 0x0806, then the ARP
 * body with target MAC all zeros. Returns the frame length (42). */
size_t arp_build_request(uint8_t *frame, const uint8_t src_mac[6], uint32_t src_ip, uint32_t target_ip);

/*
 * One-line, tcpdump-style description of a frame, written into out (always NUL-terminated).
 * Format (tests match these exactly):
 *
 *   <src mac> > <dst mac> [vlan <id> ]<rest>
 *
 *   <rest> for ARP request :  ARP request who-has <target ip> tell <sender ip>
 *   <rest> for ARP reply   :  ARP reply <sender ip> is-at <sender mac>
 *   <rest> for IPv4        :  IPv4 <src ip> > <dst ip> proto <n> ttl <n> len <total length>
 *   <rest> for ICMP (proto 1) adds:  icmp type <t> code <c>     e.g. "... len 84 icmp type 8 code 0"
 *   <rest> for other types :  ethertype 0x<4 lowercase hex digits> len <frame length>
 *   malformed ARP/IPv4 (too short, bad version/ihl, bad ARP fields): "<type> malformed"
 *                              where <type> is "ARP" or "IPv4"
 *   frame shorter than 14 bytes (no Ethernet header at all): exactly "truncated"
 *
 * Returns 0. (IPv4 checksum validation is not required here; that comes in M3.)
 */
int eth_describe(const uint8_t *frame, size_t len, char *out, size_t out_size);

#endif
