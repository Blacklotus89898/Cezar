#include "server.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/socket.h>
#include <unistd.h>

#define MAX_LINE (1u << 20)
#define MAX_EVENTS 64

/* A growable byte buffer. Given — the exercise is the event loop, not realloc. */
struct buf {
    char *data;
    size_t len, cap;
};

static int buf_append(struct buf *b, const char *p, size_t n)
{
    if (b->len + n > b->cap) {
        size_t cap = b->cap ? b->cap : 4096;
        while (cap < b->len + n)
            cap *= 2;
        char *d = realloc(b->data, cap);
        if (!d)
            return -1;
        b->data = d;
        b->cap = cap;
    }
    memcpy(b->data + b->len, p, n);
    b->len += n;
    return 0;
}

static void buf_consume(struct buf *b, size_t n)
{
    memmove(b->data, b->data + n, b->len - n);
    b->len -= n;
}

struct conn {
    int fd;
    struct buf in, out;
};

struct server {
    int listen_fd;
    int epoll_fd;
    int stop_fd; /* eventfd */
    uint16_t port;
    long clients;
    long commands;
};

static int set_nonblocking(int fd)
{
    int fl = fcntl(fd, F_GETFL, 0);
    return fl < 0 ? -1 : fcntl(fd, F_SETFL, fl | O_NONBLOCK);
}

struct server *server_create(const char *bind_ip, uint16_t port)
{
    struct server *s = calloc(1, sizeof *s);
    if (!s)
        return NULL;
    s->listen_fd = s->epoll_fd = s->stop_fd = -1;

    s->listen_fd = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (s->listen_fd < 0)
        goto fail;
    int one = 1;
    setsockopt(s->listen_fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    struct sockaddr_in addr = {.sin_family = AF_INET, .sin_port = htons(port)};
    if (inet_pton(AF_INET, bind_ip, &addr.sin_addr) != 1)
        goto fail;
    if (bind(s->listen_fd, (struct sockaddr *)&addr, sizeof addr) != 0)
        goto fail;
    if (listen(s->listen_fd, SOMAXCONN) != 0)
        goto fail;
    socklen_t alen = sizeof addr;
    getsockname(s->listen_fd, (struct sockaddr *)&addr, &alen);
    s->port = ntohs(addr.sin_port);

    s->epoll_fd = epoll_create1(EPOLL_CLOEXEC);
    s->stop_fd = eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    if (s->epoll_fd < 0 || s->stop_fd < 0)
        goto fail;
    /* data.ptr == NULL marks the listener, data.ptr == s marks the stop eventfd,
     * anything else is a struct conn *. */
    struct epoll_event ev = {.events = EPOLLIN, .data.ptr = NULL};
    if (epoll_ctl(s->epoll_fd, EPOLL_CTL_ADD, s->listen_fd, &ev) != 0)
        goto fail;
    ev.data.ptr = s;
    if (epoll_ctl(s->epoll_fd, EPOLL_CTL_ADD, s->stop_fd, &ev) != 0)
        goto fail;
    return s;
fail:
    server_destroy(s);
    return NULL;
}

uint16_t server_port(const struct server *s)
{
    return s->port;
}

void server_stop(struct server *s)
{
    uint64_t one = 1;
    ssize_t r = write(s->stop_fd, &one, sizeof one); /* write() is async-signal-safe */
    (void)r;
}

void server_destroy(struct server *s)
{
    if (!s)
        return;
    if (s->listen_fd >= 0)
        close(s->listen_fd);
    if (s->epoll_fd >= 0)
        close(s->epoll_fd);
    if (s->stop_fd >= 0)
        close(s->stop_fd);
    free(s);
}


int server_run(struct server *s)
{
    /* TODO: the event loop.
     *   loop: n = epoll_wait(...)
     *     data.ptr == NULL → accept4() in a loop until EAGAIN; for each client allocate a
     *                        struct conn and epoll_ctl ADD with EPOLLIN|EPOLLOUT|EPOLLRDHUP|EPOLLET
     *     data.ptr == s    → stop requested: close every client and return 0
     *     otherwise        → struct conn *: read until EAGAIN into c->in, handle each complete
     *                        line (append the response to c->out), then send() c->out until
     *                        EAGAIN; close on EOF/error/EPOLLHUP
     * Helpers you have: buf_append, buf_consume, set_nonblocking. Keep s->clients and
     * s->commands up to date for STATS. Write it in small helper functions. */
    (void)buf_append;
    (void)buf_consume;
    (void)set_nonblocking;
    return -1;
}
