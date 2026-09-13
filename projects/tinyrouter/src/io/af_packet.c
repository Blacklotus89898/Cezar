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
    int fd = socket(AF_PACKET, SOCK_RAW | SOCK_CLOEXEC, htons(ETH_P_ALL));
    if (fd < 0)
        return -1;

    struct ifreq ifr;
    memset(&ifr, 0, sizeof ifr);
    strcpy(ifr.ifr_name, ifname); /* length checked above: IFNAMSIZ == 16 */
    if (ioctl(fd, SIOCGIFINDEX, &ifr) < 0)
        goto fail;
    pi->ifindex = ifr.ifr_ifindex;
    if (ioctl(fd, SIOCGIFHWADDR, &ifr) < 0)
        goto fail;
    memcpy(pi->mac, ifr.ifr_hwaddr.sa_data, 6);

    struct sockaddr_ll sll;
    memset(&sll, 0, sizeof sll);
    sll.sll_family = AF_PACKET;
    sll.sll_protocol = htons(ETH_P_ALL);
    sll.sll_ifindex = pi->ifindex;
    if (bind(fd, (struct sockaddr *)&sll, sizeof sll) < 0)
        goto fail;

    struct packet_mreq mr;
    memset(&mr, 0, sizeof mr);
    mr.mr_ifindex = pi->ifindex;
    mr.mr_type = PACKET_MR_PROMISC;
    if (setsockopt(fd, SOL_PACKET, PACKET_ADD_MEMBERSHIP, &mr, sizeof mr) < 0)
        goto fail;

    pi->fd = fd;
    return 0;
fail:;
    int saved = errno; /* close() may clobber errno */
    close(fd);
    errno = saved;
    return -1;
}

ssize_t pkt_recv(struct pkt_if *pi, uint8_t *buf, size_t cap)
{
    for (;;) {
        struct sockaddr_ll from;
        socklen_t fromlen = sizeof from;
        ssize_t n = recvfrom(pi->fd, buf, cap, 0, (struct sockaddr *)&from, &fromlen);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (from.sll_pkttype == PACKET_OUTGOING)
            continue; /* our own transmissions echoed back */
        return n;
    }
}

ssize_t pkt_send(struct pkt_if *pi, const uint8_t *frame, size_t len)
{
    for (;;) {
        ssize_t n = send(pi->fd, frame, len, 0); /* bound socket: no address needed */
        if (n < 0 && errno == EINTR)
            continue;
        return n;
    }
}

void pkt_close(struct pkt_if *pi)
{
    if (pi->fd >= 0)
        close(pi->fd);
    pi->fd = -1;
}
