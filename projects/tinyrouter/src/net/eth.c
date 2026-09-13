#include "eth.h"

#include <stdio.h>
#include <string.h>

const uint8_t MAC_BROADCAST[6] = {0xff, 0xff, 0xff, 0xff, 0xff, 0xff};

static uint16_t rd16(const uint8_t *p)
{
    return (uint16_t)((p[0] << 8) | p[1]);
}

static uint32_t rd32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static void wr16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v >> 8);
    p[1] = (uint8_t)v;
}

static void wr32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24);
    p[1] = (uint8_t)(v >> 16);
    p[2] = (uint8_t)(v >> 8);
    p[3] = (uint8_t)v;
}

char *format_mac(const uint8_t mac[6], char *buf)
{
    snprintf(buf, 18, "%02x:%02x:%02x:%02x:%02x:%02x", mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    return buf;
}

char *format_ip(uint32_t ip, char *buf)
{
    snprintf(buf, 16, "%u.%u.%u.%u", (unsigned)(ip >> 24) & 0xFF, (unsigned)(ip >> 16) & 0xFF,
             (unsigned)(ip >> 8) & 0xFF, (unsigned)ip & 0xFF);
    return buf;
}

int arp_parse(const uint8_t *p, size_t len, struct arp_msg *out)
{
    if (len < ARP_LEN)
        return -1;
    if (rd16(p) != 1 || rd16(p + 2) != ETHERTYPE_IPV4 || p[4] != 6 || p[5] != 4)
        return -1;
    uint16_t op = rd16(p + 6);
    if (op != ARP_OP_REQUEST && op != ARP_OP_REPLY)
        return -1;
    out->op = op;
    memcpy(out->sender_mac, p + 8, 6);
    out->sender_ip = rd32(p + 14);
    memcpy(out->target_mac, p + 18, 6);
    out->target_ip = rd32(p + 24);
    return 0;
}

size_t arp_build_request(uint8_t *frame, const uint8_t src_mac[6], uint32_t src_ip, uint32_t target_ip)
{
    memcpy(frame, MAC_BROADCAST, 6);
    memcpy(frame + 6, src_mac, 6);
    wr16(frame + 12, ETHERTYPE_ARP);
    uint8_t *a = frame + ETH_HDR_LEN;
    wr16(a, 1);              /* htype: Ethernet */
    wr16(a + 2, ETHERTYPE_IPV4);
    a[4] = 6;                /* hlen */
    a[5] = 4;                /* plen */
    wr16(a + 6, ARP_OP_REQUEST);
    memcpy(a + 8, src_mac, 6);
    wr32(a + 14, src_ip);
    memset(a + 18, 0, 6);    /* target MAC unknown: that's the question */
    wr32(a + 24, target_ip);
    return ETH_HDR_LEN + ARP_LEN;
}

int eth_describe(const uint8_t *frame, size_t len, char *out, size_t out_size)
{
    if (out_size == 0)
        return 0;
    if (len < ETH_HDR_LEN) {
        snprintf(out, out_size, "truncated");
        return 0;
    }
    char smac[18], dmac[18], a[16], b[16];
    size_t off = 12;
    uint16_t type = rd16(frame + off);
    off += 2;
    int n = snprintf(out, out_size, "%s > %s ", format_mac(frame + 6, smac), format_mac(frame, dmac));
    if (n < 0 || (size_t)n >= out_size)
        return 0;
    size_t used = (size_t)n;

    if (type == ETHERTYPE_VLAN && len >= off + 4) {
        n = snprintf(out + used, out_size - used, "vlan %u ", (unsigned)(rd16(frame + off) & 0x0FFF));
        if (n < 0 || (size_t)n >= out_size - used)
            return 0;
        used += (size_t)n;
        type = rd16(frame + off + 2);
        off += 4;
    }

    const uint8_t *p = frame + off;
    size_t avail = len - off;
    char *rest = out + used;
    size_t room = out_size - used;

    if (type == ETHERTYPE_ARP) {
        struct arp_msg m;
        if (arp_parse(p, avail, &m) != 0)
            snprintf(rest, room, "ARP malformed");
        else if (m.op == ARP_OP_REQUEST)
            snprintf(rest, room, "ARP request who-has %s tell %s", format_ip(m.target_ip, a),
                     format_ip(m.sender_ip, b));
        else
            snprintf(rest, room, "ARP reply %s is-at %s", format_ip(m.sender_ip, a),
                     format_mac(m.sender_mac, smac));
    } else if (type == ETHERTYPE_IPV4) {
        size_t ihl = avail >= 1 ? (size_t)(p[0] & 0x0F) * 4 : 0;
        if (avail < 20 || (p[0] >> 4) != 4 || ihl < 20 || ihl > avail) {
            snprintf(rest, room, "IPv4 malformed");
        } else {
            int k = snprintf(rest, room, "IPv4 %s > %s proto %u ttl %u len %u", format_ip(rd32(p + 12), a),
                             format_ip(rd32(p + 16), b), p[9], p[8], rd16(p + 2));
            if (p[9] == 1 && avail >= ihl + 2 && k > 0 && (size_t)k < room)
                snprintf(rest + k, room - (size_t)k, " icmp type %u code %u", p[ihl], p[ihl + 1]);
        }
    } else {
        snprintf(rest, room, "ethertype 0x%04x len %zu", type, len);
    }
    return 0;
}
