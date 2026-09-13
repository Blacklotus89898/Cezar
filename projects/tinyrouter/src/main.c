/*
 * tinyrouter: entry point.
 *
 * M1 tools (this file is provided; the work is in src/io/af_packet.c and src/net/eth.c):
 *   tinyrouter --dump -i eth0 [-i eth1 ...] [--count N]
 *       print a one-line description of every frame received (like tcpdump -en)
 *   tinyrouter --arping -i eth0 --src 10.1.0.1 --target 10.1.0.2 [--timeout-ms 2000]
 *       send an ARP request from our own MAC and wait for the reply
 *
 * M2+ will add the actual router mode: tinyrouter -c lab/r1.conf
 */
#include "io/af_packet.h"
#include "net/eth.h"

#include <arpa/inet.h>
#include <errno.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define MAX_IFS 8

static volatile sig_atomic_t g_stop;

static void on_signal(int sig)
{
    (void)sig;
    g_stop = 1;
}

static void install_signals(void)
{
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_signal; /* no SA_RESTART: poll() returns EINTR so we notice */
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
}

static long now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;
}

static int parse_ip(const char *s, uint32_t *out)
{
    struct in_addr a;
    if (inet_pton(AF_INET, s, &a) != 1)
        return -1;
    *out = ntohl(a.s_addr);
    return 0;
}

static void usage(void)
{
    fprintf(stderr,
            "usage:\n"
            "  tinyrouter --dump -i IFACE [-i IFACE ...] [--count N]\n"
            "  tinyrouter --arping -i IFACE --src IP --target IP [--timeout-ms MS]\n"
            "(router mode arrives in milestone M2: see docs/ROADMAP.md)\n");
}

static int open_all(struct pkt_if *ifs, const char **names, int n)
{
    for (int i = 0; i < n; i++) {
        if (pkt_open(&ifs[i], names[i]) != 0) {
            fprintf(stderr, "pkt_open(%s): %s\n", names[i], strerror(errno));
            for (int j = 0; j < i; j++)
                pkt_close(&ifs[j]);
            return -1;
        }
    }
    return 0;
}

static int run_dump(const char **names, int n, long count)
{
    struct pkt_if ifs[MAX_IFS];
    struct pollfd pfds[MAX_IFS];
    if (open_all(ifs, names, n) != 0)
        return 1;
    for (int i = 0; i < n; i++) {
        char m[18];
        fprintf(stderr, "listening on %s (ifindex %d, mac %s)\n", ifs[i].name, ifs[i].ifindex,
                format_mac(ifs[i].mac, m));
        pfds[i] = (struct pollfd){.fd = ifs[i].fd, .events = POLLIN};
    }
    uint8_t frame[65536];
    char line[512];
    long seen = 0;
    while (!g_stop && (count <= 0 || seen < count)) {
        int r = poll(pfds, (nfds_t)n, 1000);
        if (r < 0) {
            if (errno == EINTR)
                continue;
            perror("poll");
            break;
        }
        for (int i = 0; i < n && (count <= 0 || seen < count); i++) {
            if (!(pfds[i].revents & POLLIN))
                continue;
            ssize_t len = pkt_recv(&ifs[i], frame, sizeof frame);
            if (len < 0) {
                fprintf(stderr, "pkt_recv(%s): %s\n", ifs[i].name, strerror(errno));
                g_stop = 1;
                break;
            }
            eth_describe(frame, (size_t)len, line, sizeof line);
            printf("%s: %s\n", ifs[i].name, line);
            seen++;
        }
    }
    for (int i = 0; i < n; i++)
        pkt_close(&ifs[i]);
    return 0;
}

static int run_arping(const char *ifname, uint32_t src, uint32_t target, long timeout_ms)
{
    struct pkt_if pi;
    if (open_all(&pi, &ifname, 1) != 0)
        return 1;
    uint8_t frame[65536];
    size_t n = arp_build_request(frame, pi.mac, src, target);
    if (n == 0 || pkt_send(&pi, frame, n) != (ssize_t)n) {
        fprintf(stderr, "failed to send ARP request: %s\n", n == 0 ? "arp_build_request returned 0" : strerror(errno));
        pkt_close(&pi);
        return 1;
    }
    char ip[16], mac[18];
    fprintf(stderr, "sent: who-has %s tell ", format_ip(target, ip));
    fprintf(stderr, "%s\n", format_ip(src, ip));

    long deadline = now_ms() + timeout_ms;
    int rc = 1;
    struct pollfd pfd = {.fd = pi.fd, .events = POLLIN};
    while (!g_stop) {
        long left = deadline - now_ms();
        if (left <= 0)
            break;
        int r = poll(&pfd, 1, (int)left);
        if (r <= 0) {
            if (r < 0 && errno == EINTR)
                continue;
            break;
        }
        ssize_t len = pkt_recv(&pi, frame, sizeof frame);
        if (len < 0)
            break;
        struct arp_msg m;
        if ((size_t)len >= ETH_HDR_LEN && ((frame[12] << 8) | frame[13]) == ETHERTYPE_ARP &&
            arp_parse(frame + ETH_HDR_LEN, (size_t)len - ETH_HDR_LEN, &m) == 0 &&
            m.op == ARP_OP_REPLY && m.sender_ip == target) {
            printf("reply from %s is-at %s\n", format_ip(m.sender_ip, ip), format_mac(m.sender_mac, mac));
            rc = 0;
            break;
        }
    }
    if (rc != 0)
        fprintf(stderr, "no reply within %ld ms\n", timeout_ms);
    pkt_close(&pi);
    return rc;
}

int main(int argc, char **argv)
{
    const char *ifnames[MAX_IFS];
    int nifs = 0, mode_dump = 0, mode_arping = 0;
    long count = 0, timeout_ms = 2000;
    uint32_t src = 0, target = 0;
    int have_src = 0, have_target = 0;

    setvbuf(stdout, NULL, _IOLBF, 0); /* line-buffered even when piped (tests read our output) */
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        const char *v = i + 1 < argc ? argv[i + 1] : NULL;
        if (!strcmp(a, "--dump")) {
            mode_dump = 1;
        } else if (!strcmp(a, "--arping")) {
            mode_arping = 1;
        } else if (!strcmp(a, "-i") && v) {
            if (nifs == MAX_IFS) { fprintf(stderr, "too many interfaces\n"); return 2; }
            ifnames[nifs++] = v; i++;
        } else if (!strcmp(a, "--count") && v) {
            count = strtol(v, NULL, 10); i++;
        } else if (!strcmp(a, "--timeout-ms") && v) {
            timeout_ms = strtol(v, NULL, 10); i++;
        } else if (!strcmp(a, "--src") && v) {
            if (parse_ip(v, &src) != 0) { fprintf(stderr, "bad --src\n"); return 2; }
            have_src = 1; i++;
        } else if (!strcmp(a, "--target") && v) {
            if (parse_ip(v, &target) != 0) { fprintf(stderr, "bad --target\n"); return 2; }
            have_target = 1; i++;
        } else {
            usage();
            return 2;
        }
    }
    install_signals();
    if (mode_dump && nifs > 0)
        return run_dump(ifnames, nifs, count);
    if (mode_arping && nifs == 1 && have_src && have_target)
        return run_arping(ifnames[0], src, target, timeout_ms);
    usage();
    return 2;
}
