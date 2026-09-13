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
    while (std::optional<Sample> s = queue_.pop()) { // nullopt = closed and drained → exit
        if (cfg_.process_delay.count() > 0)
            std::this_thread::sleep_for(cfg_.process_delay);
        metrics_.record(s->name, s->value);
        processed_.fetch_add(1, std::memory_order_relaxed);
    }
}

void Server::io_loop()
{
    epoll_event events[64];
    for (;;) {
        int n = ::epoll_wait(epoll_fd_, events, 64, -1);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            LOG_ERROR("epoll_wait: %s", std::strerror(errno));
            break;
        }
        bool stop_requested = false;
        for (int i = 0; i < n; i++) {
            int fd = events[i].data.fd;
            std::uint32_t ev = events[i].events;
            if (fd == listen_fd_) {
                accept_clients();
            } else if (fd == stop_fd_) {
                stop_requested = true;
            } else {
                auto it = conns_.find(fd);
                if (it == conns_.end())
                    continue; // closed earlier in this batch
                Conn &c = *it->second;
                bool alive = !(ev & (EPOLLERR | EPOLLHUP));
                if (alive && (ev & (EPOLLIN | EPOLLRDHUP)))
                    alive = on_readable(c);
                if (alive && (ev & EPOLLOUT))
                    alive = flush(c);
                if (!alive)
                    close_conn(fd);
            }
        }
        if (stop_requested)
            break;
    }
    // Graceful shutdown, in this order:
    ::epoll_ctl(epoll_fd_, EPOLL_CTL_DEL, listen_fd_, nullptr); // 1. no new clients
    std::vector<int> fds;
    for (auto &kv : conns_)
        fds.push_back(kv.first);
    for (int fd : fds)
        close_conn(fd);                                          // 2. drop every client
    queue_.close();                                              // 3. let workers drain and exit
}

void Server::accept_clients()
{
    for (;;) {
        int fd = ::accept4(listen_fd_, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC);
        if (fd < 0) {
            if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)
                LOG_WARN("accept4: %s", std::strerror(errno)); // e.g. EMFILE: out of fds
            return;
        }
        epoll_event ev{};
        ev.events = EPOLLIN | EPOLLOUT | EPOLLRDHUP | EPOLLET;
        ev.data.fd = fd;
        if (::epoll_ctl(epoll_fd_, EPOLL_CTL_ADD, fd, &ev) < 0) {
            LOG_WARN("epoll_ctl add client: %s", std::strerror(errno));
            ::close(fd);
            continue;
        }
        auto conn = std::make_unique<Conn>();
        conn->fd = fd;
        conns_[fd] = std::move(conn);
        accepted_++;
        active_++;
        LOG_DEBUG("client fd=%d connected (active=%llu)", fd, static_cast<unsigned long long>(active_.load()));
    }
}

bool Server::on_readable(Conn &c)
{
    char buf[16384];
    for (;;) {
        ssize_t n = ::read(c.fd, buf, sizeof buf);
        if (n == 0)
            return false; // orderly close by the client
        if (n < 0) {
            if (errno == EINTR)
                continue;
            if (errno == EAGAIN || errno == EWOULDBLOCK)
                break;    // drained: edge-triggered requires reading until here
            return false;
        }
        c.in.append(buf, static_cast<std::size_t>(n));

        std::size_t start = 0;
        for (;;) {
            std::size_t nl = c.in.find('\n', start);
            if (nl == std::string::npos)
                break;
            handle_line(c, std::string_view(c.in).substr(start, nl - start));
            start = nl + 1;
            if (c.closing)
                break;
        }
        c.in.erase(0, start);
        if (c.closing)
            break;
        if (c.in.size() > cfg_.max_line) {
            errors_++;
            c.out += "ERR line too long\n";
            c.closing = true;
            break;
        }
    }
    return flush(c) && !c.closing;
}

bool Server::flush(Conn &c)
{
    while (!c.out.empty()) {
        ssize_t n = ::send(c.fd, c.out.data(), c.out.size(), MSG_NOSIGNAL); // no SIGPIPE on dead peers
        if (n > 0) {
            c.out.erase(0, static_cast<std::size_t>(n));
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            return true; // socket buffer full: EPOLLOUT will fire when there's room
        } else {
            return false;
        }
    }
    return true;
}

void Server::handle_line(Conn &c, std::string_view line)
{
    Command cmd = parse_line(line);
    switch (cmd.type) {
    case CmdType::Sample:
        // May block when the queue is full: that's the backpressure. Returns false only
        // during shutdown, when the sample is intentionally not accepted.
        if (queue_.push(std::move(cmd.sample)))
            received_++;
        break;
    case CmdType::Ping:
        c.out += "PONG\n";
        break;
    case CmdType::Stats:
        c.out += format_stats();
        break;
    case CmdType::Server:
        c.out += format_server_stats();
        break;
    case CmdType::Quit:
        c.out += "BYE\n";
        c.closing = true;
        break;
    case CmdType::Invalid:
        errors_++;
        c.out += "ERR " + cmd.error + "\n";
        break;
    }
}

void Server::close_conn(int fd)
{
    auto it = conns_.find(fd);
    if (it == conns_.end())
        return;
    ::epoll_ctl(epoll_fd_, EPOLL_CTL_DEL, fd, nullptr);
    ::close(fd);
    conns_.erase(it); // unique_ptr frees the Conn and its buffers
    active_--;
    LOG_DEBUG("client fd=%d closed", fd);
}
