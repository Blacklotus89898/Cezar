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
    /* TODO(M1): length check, validate htype/ptype/hlen/plen/op, then copy the fields out. */
    (void)p;
    (void)len;
    (void)out;
    (void)rd16;
    (void)rd32;
    return -1;
}

size_t arp_build_request(uint8_t *frame, const uint8_t src_mac[6], uint32_t src_ip, uint32_t target_ip)
{
    /* TODO(M1): Ethernet header (broadcast dst) + 28-byte ARP request body. */
    (void)frame;
    (void)src_mac;
    (void)src_ip;
    (void)target_ip;
    (void)wr16;
    (void)wr32;
    return 0;
}

int eth_describe(const uint8_t *frame, size_t len, char *out, size_t out_size)
{
    /* TODO(M1): implement the format documented in eth.h. Build it up with snprintf,
     * tracking how many bytes you've used; check lengths before every read. */
    (void)frame;
    (void)len;
    if (out_size > 0)
        out[0] = '\0';
    return 0;
}
