#include "server.h"
#include "test.h"

#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <pthread.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

struct running {
    struct server *s;
    pthread_t th;
    int rc;
};

static void *run_thread(void *arg)
{
    struct running *r = arg;
    r->rc = server_run(r->s);
    return NULL;
}

static int start(struct running *r)
{
    r->s = server_create("127.0.0.1", 0);
    if (!r->s)
        return -1;
    r->rc = -99;
    return pthread_create(&r->th, NULL, run_thread, r);
}

static int finish(struct running *r)
{
    server_stop(r->s);
    pthread_join(r->th, NULL);
    server_destroy(r->s);
    return r->rc;
}

static int dial(uint16_t port)
{
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(port)};
    inet_pton(AF_INET, "127.0.0.1", &a.sin_addr);
    struct timeval tv = {.tv_sec = 3};
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv); /* never hang on an unfinished server */
    int one = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    if (connect(fd, (struct sockaddr *)&a, sizeof a) != 0) {
        close(fd);
        return -1;
    }
    return fd;
}

static int send_all(int fd, const char *p, size_t n)
{
    while (n > 0) {
        ssize_t w = send(fd, p, n, MSG_NOSIGNAL);
        if (w <= 0)
            return -1;
        p += w;
        n -= (size_t)w;
    }
    return 0;
}

/* Read one '\n'-terminated line (without the newline) into buf. Returns length or -1. */
static long read_line(int fd, char *buf, size_t cap)
{
    size_t n = 0;
    while (n + 1 < cap) {
        ssize_t r = recv(fd, buf + n, 1, 0);
        if (r <= 0)
            return -1;
        if (buf[n] == '\n') {
            buf[n] = '\0';
            return (long)n;
        }
        n++;
    }
    return -1;
}

TEST(ping_and_echo)
{
    struct running r;
    CHECK_EQ(start(&r), 0);
    int fd = dial(server_port(r.s));
    CHECK(fd >= 0);
    char line[128];
    send_all(fd, "PING\n", 5);
    CHECK_EQ(read_line(fd, line, sizeof line), 4);
    CHECK_STREQ(line, "PONG");
    send_all(fd, "ECHO show ip route\n", 19);
    read_line(fd, line, sizeof line);
    CHECK_STREQ(line, "show ip route");
    send_all(fd, "BOGUS\n", 6);
    read_line(fd, line, sizeof line);
    CHECK_STREQ(line, "ERR unknown");
    close(fd);
    CHECK_EQ(finish(&r), 0);
}

TEST(pipelined_commands_in_one_write)
{
    struct running r;
    CHECK_EQ(start(&r), 0);
    int fd = dial(server_port(r.s));
    char line[128];
    const char *batch = "PING\nECHO a\nECHO b\nPING\n";
    send_all(fd, batch, strlen(batch));
    const char *want[] = {"PONG", "a", "b", "PONG"};
    for (int i = 0; i < 4; i++) {
        CHECK(read_line(fd, line, sizeof line) >= 0);
        CHECK_STREQ(line, want[i]);
    }
    close(fd);
    CHECK_EQ(finish(&r), 0);
}

TEST(command_split_across_writes)
{
    struct running r;
    CHECK_EQ(start(&r), 0);
    int fd = dial(server_port(r.s));
    const char *msg = "ECHO fragmented-by-tcp\n";
    for (size_t i = 0; i < strlen(msg); i++) {
        send_all(fd, msg + i, 1);
        usleep(2000);
    }
    char line[128];
    CHECK(read_line(fd, line, sizeof line) >= 0);
    CHECK_STREQ(line, "fragmented-by-tcp");
    close(fd);
    CHECK_EQ(finish(&r), 0);
}

TEST(large_response_exercises_partial_writes)
{
    struct running r;
    CHECK_EQ(start(&r), 0);
    int fd = dial(server_port(r.s));
    size_t n = 600000; /* much larger than socket buffers */
    char *req = malloc(n + 6);
    memcpy(req, "ECHO ", 5);
    for (size_t i = 0; i < n; i++)
        req[5 + i] = (char)('a' + i % 26);
    req[5 + n] = '\n';
    CHECK_EQ(send_all(fd, req, n + 6), 0);
    char *resp = malloc(n + 1);
    size_t got = 0;
    while (got < n + 1) {
        ssize_t k = recv(fd, resp + got, n + 1 - got, 0);
        if (k <= 0)
            break;
        got += (size_t)k;
    }
    int same = got == n + 1 && memcmp(resp, req + 5, n + 1) == 0;
    free(req);
    free(resp);
    close(fd);
    CHECK_EQ(finish(&r), 0);
    CHECK_EQ(got, n + 1);
    CHECK(same);
}

struct client_job {
    uint16_t port;
    int id;
    int errors;
};

static void *client_worker(void *arg)
{
    struct client_job *j = arg;
    int fd = dial(j->port);
    if (fd < 0) {
        j->errors = 1000;
        return NULL;
    }
    char req[64], line[64];
    for (int i = 0; i < 100; i++) {
        int len = snprintf(req, sizeof req, "ECHO c%d-%d\n", j->id, i);
        if (send_all(fd, req, (size_t)len) != 0 || read_line(fd, line, sizeof line) < 0) {
            j->errors++;
            break;
        }
        req[len - 1] = '\0';
        if (strcmp(line, req + 5) != 0)
            j->errors++;
    }
    close(fd);
    return NULL;
}

TEST(many_concurrent_clients)
{
    enum { C = 50 };
    struct running r;
    CHECK_EQ(start(&r), 0);
    pthread_t th[C];
    struct client_job jobs[C];
    for (int i = 0; i < C; i++) {
        jobs[i] = (struct client_job){server_port(r.s), i, 0};
        pthread_create(&th[i], NULL, client_worker, &jobs[i]);
    }
    int errors = 0;
    for (int i = 0; i < C; i++) {
        pthread_join(th[i], NULL);
        errors += jobs[i].errors;
    }
    CHECK_EQ(finish(&r), 0);
    CHECK_EQ(errors, 0);
}

TEST(stats_tracks_clients_and_commands)
{
    struct running r;
    CHECK_EQ(start(&r), 0);
    int a = dial(server_port(r.s)), b = dial(server_port(r.s)), c = dial(server_port(r.s));
    char line[128];
    send_all(a, "PING\n", 5);
    read_line(a, line, sizeof line);
    close(b);
    usleep(100000); /* let the server notice the close */
    send_all(c, "STATS\n", 6);
    CHECK(read_line(c, line, sizeof line) >= 0);
    CHECK_STREQ(line, "clients=2 commands=2");
    close(a);
    close(c);
    CHECK_EQ(finish(&r), 0);
}

TEST(stop_closes_connected_clients)
{
    struct running r;
    CHECK_EQ(start(&r), 0);
    int fd = dial(server_port(r.s));
    usleep(50000);
    CHECK_EQ(finish(&r), 0); /* server returns and closes our connection */
    char ch;
    CHECK_EQ(recv(fd, &ch, 1, 0), 0); /* orderly EOF */
    close(fd);
}
