#include "server.hpp"

#include "log.hpp"

#include <arpa/inet.h>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <netinet/in.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <sys/socket.h>
#include <system_error>
#include <unistd.h>

static std::system_error sys_error(const char *what)
{
    return std::system_error(errno, std::generic_category(), what);
}

Server::Server(ServerConfig cfg) : cfg_(std::move(cfg)), queue_(cfg_.queue_capacity) {}

Server::~Server()
{
    stop();
    for (int fd : {listen_fd_, epoll_fd_, stop_fd_})
        if (fd >= 0)
            ::close(fd);
}

// ---------------------------------------------------------------------------------------------
// Provided: socket setup, thread lifecycle, stats formatting.
// ---------------------------------------------------------------------------------------------

void Server::start()
{
    std::lock_guard<std::mutex> lk(lifecycle_mu_);
    if (started_)
        return;

    listen_fd_ = ::socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (listen_fd_ < 0)
        throw sys_error("socket");
    int one = 1;
    ::setsockopt(listen_fd_, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(cfg_.port);
    if (::inet_pton(AF_INET, cfg_.bind_address.c_str(), &addr.sin_addr) != 1) {
        errno = EINVAL;
        throw sys_error("inet_pton");
    }
    if (::bind(listen_fd_, reinterpret_cast<sockaddr *>(&addr), sizeof addr) < 0)
        throw sys_error("bind");
    if (::listen(listen_fd_, SOMAXCONN) < 0)
        throw sys_error("listen");
    socklen_t alen = sizeof addr;
    ::getsockname(listen_fd_, reinterpret_cast<sockaddr *>(&addr), &alen);
    port_ = ntohs(addr.sin_port);

    epoll_fd_ = ::epoll_create1(EPOLL_CLOEXEC);
    stop_fd_ = ::eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
    if (epoll_fd_ < 0 || stop_fd_ < 0)
        throw sys_error("epoll/eventfd");
    epoll_event ev{};
    ev.events = EPOLLIN;
    ev.data.fd = listen_fd_; // we tag events by fd: listen_fd_, stop_fd_, or a client fd
    if (::epoll_ctl(epoll_fd_, EPOLL_CTL_ADD, listen_fd_, &ev) < 0)
        throw sys_error("epoll_ctl listen");
    ev.data.fd = stop_fd_;
    if (::epoll_ctl(epoll_fd_, EPOLL_CTL_ADD, stop_fd_, &ev) < 0)
        throw sys_error("epoll_ctl eventfd");

    std::size_t n = cfg_.workers ? cfg_.workers : 1;
    for (std::size_t i = 0; i < n; i++)
        workers_.emplace_back([this] { worker_loop(); });
    io_thread_ = std::thread([this] { io_loop(); });
    started_ = true;
    LOG_INFO("listening on %s:%u (workers=%zu queue=%zu)", cfg_.bind_address.c_str(), port_, n, cfg_.queue_capacity);
}

void Server::stop()
{
    std::lock_guard<std::mutex> lk(lifecycle_mu_);
    if (!started_ || stopped_) {
        stopped_ = true;
        return;
    }
    stopped_ = true;
    LOG_INFO("shutdown requested");
    std::uint64_t one = 1;
    if (::write(stop_fd_, &one, sizeof one) < 0) // wakes epoll_wait in io_loop()
        LOG_ERROR("eventfd write: %s", std::strerror(errno));
    io_thread_.join(); // io_loop closes clients and the queue before returning
    for (auto &w : workers_)
        w.join();      // workers drain the queue, then exit
    LOG_INFO("stopped: received=%llu processed=%llu", static_cast<unsigned long long>(received_.load()),
             static_cast<unsigned long long>(processed_.load()));
}

ServerStats Server::stats() const
{
    ServerStats s;
    s.connections_accepted = accepted_.load();
    s.connections_active = active_.load();
    s.samples_received = received_.load();
    s.samples_processed = processed_.load();
    s.parse_errors = errors_.load();
    s.queue_depth = queue_.size();
    return s;
}

std::string Server::format_stats() const
{
    std::string out;
    char line[256];
    for (const MetricSnapshot &m : metrics_.snapshot()) {
        std::snprintf(line, sizeof line, "metric %s count=%llu sum=%.6g min=%.6g max=%.6g mean=%.6g\n", m.name.c_str(),
                      static_cast<unsigned long long>(m.count), m.sum, m.min, m.max, m.mean());
        out += line;
    }
    out += "END\n";
    return out;
}

std::string Server::format_server_stats() const
{
    ServerStats s = stats();
    char line[256];
    std::snprintf(line, sizeof line, "connections=%llu active=%llu received=%llu processed=%llu errors=%llu queue=%zu\n",
                  static_cast<unsigned long long>(s.connections_accepted),
                  static_cast<unsigned long long>(s.connections_active),
                  static_cast<unsigned long long>(s.samples_received),
                  static_cast<unsigned long long>(s.samples_processed),
                  static_cast<unsigned long long>(s.parse_errors), s.queue_depth);
    return line;
}

// ---------------------------------------------------------------------------------------------
// Your work: the worker loop and the I/O thread.
// ---------------------------------------------------------------------------------------------

void Server::worker_loop()
{
    // TODO: pop samples until the queue is closed and drained. For each one: sleep
    //       cfg_.process_delay if > 0, record it in metrics_, count processed_.
}

void Server::io_loop()
{
    // TODO: the event loop. Outline:
    //   loop:
    //     n = epoll_wait(epoll_fd_, events, 64, -1)          (retry on EINTR)
    //     for each event, by events[i].data.fd:
    //       listen_fd_ → accept_clients()
    //       stop_fd_   → remember that stop was requested (finish this batch, then leave the loop)
    //       client fd  → look it up in conns_ (skip if already closed);
    //                    EPOLLERR/EPOLLHUP → close; EPOLLIN/EPOLLRDHUP → on_readable();
    //                    EPOLLOUT → flush(); close_conn(fd) if either returned false
    //   after the loop (graceful shutdown, in this order):
    //     1. epoll_ctl DEL the listen socket   2. close_conn() every client
    //     3. queue_.close()   ← if you forget this, workers wait forever and stop() hangs
}

void Server::accept_clients()
{
    // TODO: loop accept4(listen_fd_, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC) until it fails
    //       (EAGAIN = no more pending). For each client: epoll_ctl ADD with
    //       EPOLLIN | EPOLLOUT | EPOLLRDHUP | EPOLLET and data.fd = fd; store a Conn in conns_;
    //       count accepted_ and active_.
}

bool Server::on_readable(Conn &c)
{
    // TODO (edge-triggered epoll): read() in a loop until EAGAIN (0 = client closed → return false).
    //   Append to c.in; while it contains '\n': handle_line(the line without '\n'); then erase the
    //   processed prefix. If c.in grows beyond cfg_.max_line with no newline: count an error,
    //   append "ERR line too long\n", mark closing. Finally: return flush(c) && !c.closing.
    (void)c;
    return false;
}

bool Server::flush(Conn &c)
{
    // TODO: send(..., MSG_NOSIGNAL) until c.out is empty or EAGAIN (keep the rest for EPOLLOUT).
    //       Erase what was sent. Any other error → return false.
    (void)c;
    return false;
}

void Server::handle_line(Conn &c, std::string_view line)
{
    // TODO: parse_line(line), then:
    //   Sample  → queue_.push(std::move(sample)); count received_ only if push returned true
    //   Ping    → append "PONG\n" to c.out        Stats  → append format_stats()
    //   Server  → append format_server_stats()    Quit   → append "BYE\n" and mark closing
    //   Invalid → count errors_, append "ERR <reason>\n"
    (void)c;
    (void)line;
}

void Server::close_conn(int fd)
{
    // TODO: epoll_ctl DEL, close the fd, erase it from conns_, decrement active_.
    (void)fd;
}
