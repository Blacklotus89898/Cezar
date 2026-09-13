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

/* ---------------------------------------------------------------------------- */

struct conn_list { /* all live connections, so shutdown can close them */
    struct conn **items;
    size_t len, cap;
};

static void conn_close(struct server *s, struct conn_list *cl, struct conn *c)
{
    epoll_ctl(s->epoll_fd, EPOLL_CTL_DEL, c->fd, NULL);
    close(c->fd);
    free(c->in.data);
    free(c->out.data);
    for (size_t i = 0; i < cl->len; i++) {
        if (cl->items[i] == c) {
            cl->items[i] = cl->items[--cl->len];
            break;
        }
    }
    free(c);
    s->clients--;
}

/* Try to send the whole output backlog. Returns -1 if the connection died. */
static int flush_out(struct conn *c)
{
    while (c->out.len > 0) {
        ssize_t n = send(c->fd, c->out.data, c->out.len, MSG_NOSIGNAL);
        if (n > 0) {
            buf_consume(&c->out, (size_t)n);
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            return 0; /* kernel buffer full: EPOLLOUT will fire when there's room */
        } else {
            return -1;
        }
    }
    return 0;
}

static int handle_line(struct server *s, struct conn *c, const char *line, size_t len)
{
    s->commands++;
    if (len == 4 && memcmp(line, "PING", 4) == 0)
        return buf_append(&c->out, "PONG\n", 5);
    if (len >= 5 && memcmp(line, "ECHO ", 5) == 0) {
        if (buf_append(&c->out, line + 5, len - 5) != 0)
            return -1;
        return buf_append(&c->out, "\n", 1);
    }
    if (len == 5 && memcmp(line, "STATS", 5) == 0) {
        char tmp[96];
        int n = snprintf(tmp, sizeof tmp, "clients=%ld commands=%ld\n", s->clients, s->commands);
        return buf_append(&c->out, tmp, (size_t)n);
    }
    return buf_append(&c->out, "ERR unknown\n", 12);
}

/* Read until EAGAIN, process complete lines. Returns -1 if the conn should close. */
static int on_readable(struct server *s, struct conn *c)
{
    char chunk[65536];
    for (;;) {
        ssize_t n = read(c->fd, chunk, sizeof chunk);
        if (n == 0)
            return -1; /* peer closed */
        if (n < 0) {
            if (errno == EINTR)
                continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK)
                break;
            return -1;
        }
        if (buf_append(&c->in, chunk, (size_t)n) != 0)
            return -1;

        size_t start = 0;
        for (;;) {
            char *nl = memchr(c->in.data + start, '\n', c->in.len - start);
            if (!nl)
                break;
            size_t line_len = (size_t)(nl - (c->in.data + start));
            if (line_len > 0 && c->in.data[start + line_len - 1] == '\r')
                line_len--; /* tolerate CRLF (telnet/nc) */
            if (handle_line(s, c, c->in.data + start, line_len) != 0)
                return -1;
            start = (size_t)(nl - c->in.data) + 1;
        }
        buf_consume(&c->in, start);
        if (c->in.len > MAX_LINE)
            return -1; /* line too long: drop the client */
    }
    return flush_out(c);
}

static void on_accept(struct server *s, struct conn_list *cl)
{
    for (;;) {
        int fd = accept4(s->listen_fd, NULL, NULL, SOCK_NONBLOCK | SOCK_CLOEXEC);
        if (fd < 0) {
            /* EAGAIN: drained. Other errors (EMFILE, ECONNABORTED): try again next event. */
            return;
        }
        struct conn *c = calloc(1, sizeof *c);
        if (!c || (cl->len == cl->cap && !(cl->items = realloc(cl->items, (cl->cap = cl->cap ? cl->cap * 2 : 16) * sizeof *cl->items)))) {
            free(c);
            close(fd);
            continue;
        }
        c->fd = fd;
        struct epoll_event ev = {.events = EPOLLIN | EPOLLOUT | EPOLLRDHUP | EPOLLET, .data.ptr = c};
        if (epoll_ctl(s->epoll_fd, EPOLL_CTL_ADD, fd, &ev) != 0) {
            close(fd);
            free(c);
            continue;
        }
        cl->items[cl->len++] = c;
        s->clients++;
    }
}

int server_run(struct server *s)
{
    struct conn_list cl = {0};
    struct epoll_event events[MAX_EVENTS];
    int running = 1, rc = 0;
    (void)set_nonblocking; /* accept4 + SOCK_NONBLOCK does it atomically */

    while (running) {
        int n = epoll_wait(s->epoll_fd, events, MAX_EVENTS, -1);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            rc = -1;
            break;
        }
        for (int i = 0; i < n; i++) {
            void *tag = events[i].data.ptr;
            uint32_t evs = events[i].events;
            if (tag == NULL) {
                on_accept(s, &cl);
            } else if (tag == s) {
                running = 0;
            } else {
                struct conn *c = tag;
                int dead = 0;
                if (evs & (EPOLLERR | EPOLLHUP))
                    dead = 1;
                if (!dead && (evs & (EPOLLIN | EPOLLRDHUP)))
                    dead = on_readable(s, c) != 0;
                if (!dead && (evs & EPOLLOUT))
                    dead = flush_out(c) != 0;
                if (dead)
                    conn_close(s, &cl, c);
            }
        }
    }
    while (cl.len > 0)
        conn_close(s, &cl, cl.items[cl.len - 1]);
    free(cl.items);
    return rc;
}
