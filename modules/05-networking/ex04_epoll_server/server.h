/*
 * ex04_epoll_server — a single-threaded, non-blocking, event-driven TCP server.
 *
 * This is the architecture of nginx, Redis, most routing-protocol daemons
 * (BGP/OSPF/IS-IS speakers), and gRPC telemetry collectors: one thread, one epoll
 * instance, thousands of connections.
 *
 * Protocol (newline-terminated lines, responses end in "\n"):
 *   PING            → PONG
 *   ECHO <text>     → <text>
 *   STATS           → clients=<currently connected> commands=<total processed, incl. this one>
 *   anything else   → ERR unknown
 * A client may send many commands in one write, or one command across many writes.
 *
 * What you must get right:
 *   - Every socket is O_NONBLOCK. read/write/accept return -1 with EAGAIN when
 *     there's nothing to do — that is not an error.
 *   - EDGE-triggered (EPOLLET): you are told once per state change, so loop
 *     read()/accept() until EAGAIN or you'll stall forever.
 *   - TCP is a byte stream, not messages: buffer input per connection, extract
 *     complete lines, keep the partial tail.
 *   - Writes can be partial. Queue what didn't fit and flush on EPOLLOUT. Keep
 *     reading only while the output backlog is bounded (backpressure).
 *   - read() == 0 is orderly close. EPOLLHUP/EPOLLERR → close.
 *   - Cross-thread shutdown: server_stop() writes to an eventfd that is registered
 *     in the same epoll set, so epoll_wait wakes up.
 *   - Limit line length (1 MiB here) so one client can't eat all memory.
 *   - SIGPIPE: writing to a closed socket kills the process by default. Use
 *     send(..., MSG_NOSIGNAL).
 */
#ifndef EX04_SERVER_H
#define EX04_SERVER_H

#include <stdint.h>

struct server;

/* Bind + listen on bind_ip:port (port 0 = pick a free port). NULL on failure. */
struct server *server_create(const char *bind_ip, uint16_t port);

/* The actual bound port (useful after port 0). */
uint16_t server_port(const struct server *s);

/* Run the event loop until server_stop() is called. Returns 0 (or -1 on fatal error).
 * All client connections are closed before returning. */
int server_run(struct server *s);

/* Thread-safe and async-signal-safe: ask server_run to return. */
void server_stop(struct server *s);

void server_destroy(struct server *s);

#endif
