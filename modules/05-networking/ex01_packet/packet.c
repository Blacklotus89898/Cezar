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


uint16_t inet_checksum(const uint8_t *data, size_t len)
{
    (void)data;
    (void)len;
    return 0; /* TODO: sum 16-bit words, fold carries, complement */
}

enum pkt_status parse_packet(const uint8_t *frame, size_t len, struct pkt_info *out)
{
    memset(out, 0, sizeof *out);
    (void)frame;
    (void)len;
    (void)rd16;
    (void)rd32;
    /* TODO: Ethernet → optional VLAN → IPv4 (validate!) → TCP/UDP. Follow the
     * status codes in packet.h; check every length before you read. */
    return PKT_TRUNCATED;
}

int l4_checksum_valid(const struct pkt_info *p)
{
    (void)p;
    return -1; /* TODO: pseudo-header (src, dst, 0, proto, L4 length) + segment */
}

int ipv4_decrement_ttl(uint8_t *ip_header)
{
    (void)ip_header;
    return -1; /* TODO */
}
