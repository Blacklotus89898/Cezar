#include "af_packet.h"

#include <arpa/inet.h>
#include <errno.h>
#include <linux/if_ether.h> /* ETH_P_ALL */
#include <net/if.h>          /* struct ifreq */
#include <netpacket/packet.h> /* struct sockaddr_ll, struct packet_mreq */
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

int pkt_open(struct pkt_if *pi, const char *ifname)
{
    memset(pi, 0, sizeof *pi);
    pi->fd = -1;
    if (strlen(ifname) >= sizeof pi->name) {
        errno = ENAMETOOLONG;
        return -1;
    }
    strcpy(pi->name, ifname);
    /* TODO(M1): steps 1-5 from af_packet.h. On any failure: close the socket, keep errno, return -1. */
    errno = ENOSYS;
    return -1;
}

ssize_t pkt_recv(struct pkt_if *pi, uint8_t *buf, size_t cap)
{
    /* TODO(M1): recvfrom() with a struct sockaddr_ll; retry on EINTR; skip PACKET_OUTGOING. */
    (void)pi;
    (void)buf;
    (void)cap;
    errno = ENOSYS;
    return -1;
}

ssize_t pkt_send(struct pkt_if *pi, const uint8_t *frame, size_t len)
{
    /* TODO(M1): send() the frame on the bound socket; retry on EINTR. */
    (void)pi;
    (void)frame;
    (void)len;
    errno = ENOSYS;
    return -1;
}

void pkt_close(struct pkt_if *pi)
{
    if (pi->fd >= 0)
        close(pi->fd);
    pi->fd = -1;
}
