/*
 * af_packet: send and receive whole Ethernet frames on one interface (Milestone M1).
 *
 * socket(AF_PACKET, SOCK_RAW, htons(ETH_P_ALL)) gives you every frame on the wire,
 * link-layer header included, bypassing the kernel's IP stack. It needs CAP_NET_RAW (root).
 *
 *   pkt_open:
 *     1. socket(AF_PACKET, SOCK_RAW | SOCK_CLOEXEC, htons(ETH_P_ALL))
 *     2. ioctl(fd, SIOCGIFINDEX, &ifr)   → ifr.ifr_ifindex   (struct ifreq, <net/if.h>)
 *     3. ioctl(fd, SIOCGIFHWADDR, &ifr)  → ifr.ifr_hwaddr.sa_data[0..5] is the MAC
 *     4. bind(fd, struct sockaddr_ll { sll_family=AF_PACKET, sll_protocol=htons(ETH_P_ALL),
 *                                      sll_ifindex=ifindex })   ← otherwise you get ALL interfaces
 *     5. setsockopt(fd, SOL_PACKET, PACKET_ADD_MEMBERSHIP,
 *                   struct packet_mreq { mr_ifindex=ifindex, mr_type=PACKET_MR_PROMISC })
 *        promiscuous: receive frames addressed to other MACs too (a router/bridge needs this)
 *
 *   pkt_recv: recvfrom() with a struct sockaddr_ll. AF_PACKET also shows you the frames
 *     YOUR OWN socket sent (sll_pkttype == PACKET_OUTGOING). Skip those, or your router
 *     will "receive" everything it transmits.
 *
 *   pkt_send: send() the complete frame (dst MAC, src MAC, ethertype, payload). The kernel
 *     does not add or fix anything. Frames < 60 bytes are padded by the driver on real
 *     NICs; veth doesn't care.
 *
 * All functions return -1 and leave errno set on failure.
 */
#ifndef TR_AF_PACKET_H
#define TR_AF_PACKET_H

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>

struct pkt_if {
    int fd;
    int ifindex;
    uint8_t mac[6];
    char name[16];
};

int pkt_open(struct pkt_if *pi, const char *ifname);

/* Blocks until a frame arrives (use poll() on pi->fd first to avoid blocking).
 * Returns the frame length (truncated to cap), or -1. Never returns our own outgoing frames. */
ssize_t pkt_recv(struct pkt_if *pi, uint8_t *buf, size_t cap);

ssize_t pkt_send(struct pkt_if *pi, const uint8_t *frame, size_t len);

void pkt_close(struct pkt_if *pi);

#endif
