#include "packet.h"

#include <string.h>

static uint16_t rd16(const uint8_t *p)
{
    return (uint16_t)((p[0] << 8) | p[1]);
}

static uint32_t rd32(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

/* Accumulate 16-bit big-endian words into a 32-bit sum (no folding yet). */
static uint32_t sum_words(uint32_t sum, const uint8_t *data, size_t len)
{
    size_t i = 0;
    for (; i + 1 < len; i += 2)
        sum += rd16(data + i);
    if (i < len)
        sum += (uint32_t)data[i] << 8; /* odd byte: pad with zero on the right */
    return sum;
}

static uint16_t fold(uint32_t sum)
{
    while (sum >> 16)
        sum = (sum & 0xFFFF) + (sum >> 16); /* end-around carry */
    return (uint16_t)sum;
}

uint16_t inet_checksum(const uint8_t *data, size_t len)
{
    return (uint16_t)~fold(sum_words(0, data, len));
}

enum pkt_status parse_packet(const uint8_t *frame, size_t len, struct pkt_info *out)
{
    memset(out, 0, sizeof *out);
    if (len < 14)
        return PKT_TRUNCATED;
    memcpy(out->dst_mac, frame, 6);
    memcpy(out->src_mac, frame + 6, 6);
    size_t off = 12;
    uint16_t et = rd16(frame + off);
    off += 2;
    if (et == 0x8100) {
        if (len < off + 4)
            return PKT_TRUNCATED;
        uint16_t tci = rd16(frame + off);
        out->has_vlan = 1;
        out->vlan_pcp = (uint8_t)(tci >> 13);
        out->vlan_id = tci & 0x0FFF;
        et = rd16(frame + off + 2);
        off += 4;
    }
    out->ethertype = et;
    if (et != 0x0800)
        return PKT_NOT_IPV4;

    /* ---- IPv4 ---- */
    const uint8_t *ip = frame + off;
    size_t avail = len - off;
    if (avail < 20)
        return PKT_TRUNCATED;
    size_t ihl = (size_t)(ip[0] & 0x0F) * 4;
    uint16_t total = rd16(ip + 2);
    if ((ip[0] >> 4) != 4 || ihl < 20 || total < ihl)
        return PKT_BAD_IP_HEADER;
    if (ihl > avail || total > avail)
        return PKT_TRUNCATED;

    out->l3 = ip;
    out->l3_len = total; /* ignore Ethernet padding past total length */
    out->ip_hdr_len = ihl;
    out->dscp = ip[1] >> 2;
    out->ip_id = rd16(ip + 4);
    uint16_t ff = rd16(ip + 6);
    out->dont_fragment = (ff >> 14) & 1;
    out->more_fragments = (ff >> 13) & 1;
    out->frag_offset = (uint16_t)((ff & 0x1FFF) * 8);
    out->ttl = ip[8];
    out->protocol = ip[9];
    out->src_ip = rd32(ip + 12);
    out->dst_ip = rd32(ip + 16);

    if (inet_checksum(ip, ihl) != 0)
        return PKT_BAD_CHECKSUM;

    const uint8_t *l4 = ip + ihl;
    size_t l4_len = total - ihl;
    out->l4 = l4;
    out->l4_len = l4_len;
    out->payload = l4;
    out->payload_len = l4_len;
    if (out->frag_offset != 0)
        return PKT_OK; /* no L4 header in non-first fragments */

    if (out->protocol == 6) {
        if (l4_len < 20)
            return PKT_TRUNCATED;
        size_t doff = (size_t)(l4[12] >> 4) * 4;
        if (doff < 20)
            return PKT_BAD_L4_HEADER;
        if (doff > l4_len)
            return PKT_TRUNCATED;
        out->src_port = rd16(l4);
        out->dst_port = rd16(l4 + 2);
        out->tcp_flags = l4[13];
        out->payload = l4 + doff;
        out->payload_len = l4_len - doff;
    } else if (out->protocol == 17) {
        if (l4_len < 8)
            return PKT_TRUNCATED;
        uint16_t ulen = rd16(l4 + 4);
        if (ulen < 8)
            return PKT_BAD_L4_HEADER;
        if (ulen > l4_len)
            return PKT_TRUNCATED;
        out->src_port = rd16(l4);
        out->dst_port = rd16(l4 + 2);
        out->payload = l4 + 8;
        out->payload_len = (size_t)ulen - 8;
    }
    return PKT_OK;
}

int l4_checksum_valid(const struct pkt_info *p)
{
    if (p->frag_offset != 0 || p->more_fragments || (p->protocol != 6 && p->protocol != 17))
        return -1;
    size_t seg_len = p->protocol == 17 ? (size_t)rd16(p->l4 + 4) : p->l4_len;
    if (p->protocol == 17 && rd16(p->l4 + 6) == 0)
        return 1;
    /* pseudo-header: src ip, dst ip, zero, protocol, L4 length */
    uint32_t sum = 0;
    sum += (p->src_ip >> 16) + (p->src_ip & 0xFFFF);
    sum += (p->dst_ip >> 16) + (p->dst_ip & 0xFFFF);
    sum += p->protocol;
    sum += (uint32_t)seg_len;
    sum = sum_words(sum, p->l4, seg_len);
    return fold(sum) == 0xFFFF;
}

int ipv4_decrement_ttl(uint8_t *ip_header)
{
    uint8_t ttl = ip_header[8];
    if (ttl <= 1)
        return -1;
    uint16_t old_word = rd16(ip_header + 8); /* ttl<<8 | protocol */
    uint16_t hc = rd16(ip_header + 10);
    ip_header[8] = (uint8_t)(ttl - 1);
    uint16_t new_word = rd16(ip_header + 8);
    /* RFC 1624 eqn. 3: HC' = ~(~HC + ~m + m') */
    uint32_t sum = (uint16_t)~hc;
    sum += (uint16_t)~old_word;
    sum += new_word;
    uint16_t nhc = (uint16_t)~fold(sum);
    ip_header[10] = (uint8_t)(nhc >> 8);
    ip_header[11] = (uint8_t)nhc;
    return 0;
}
