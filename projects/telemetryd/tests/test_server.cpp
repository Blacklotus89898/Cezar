#include "log.hpp"
#include "server.hpp"
#include "test.h"

#include <arpa/inet.h>
#include <chrono>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <string>
#include <sys/socket.h>
#include <sys/time.h>
#include <thread>
#include <unistd.h>
#include <vector>

using namespace std::chrono_literals;

namespace {

__attribute__((constructor)) void quiet_logs() { log_set_level(LogLevel::Warn); }

int dial(std::uint16_t port)
{
    int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    ::inet_pton(AF_INET, "127.0.0.1", &a.sin_addr);
    timeval tv{3, 0}; // never hang the test on an unfinished server
    ::setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    ::setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    int one = 1;
    ::setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    if (::connect(fd, reinterpret_cast<sockaddr *>(&a), sizeof a) < 0) {
        ::close(fd);
        return -1;
    }
    return fd;
}

bool send_all(int fd, const std::string &s)
{
    std::size_t off = 0;
    while (off < s.size()) {
        ssize_t n = ::send(fd, s.data() + off, s.size() - off, MSG_NOSIGNAL);
        if (n <= 0)
            return false;
        off += static_cast<std::size_t>(n);
    }
    return true;
}

// Returns the line without '\n'; "<EOF>" on orderly close; "<TIMEOUT>" on error/timeout.
std::string read_line(int fd)
{
    std::string line;
    char ch;
    for (;;) {
        ssize_t n = ::recv(fd, &ch, 1, 0);
        if (n == 0)
            return line.empty() ? "<EOF>" : line;
        if (n < 0)
            return "<TIMEOUT>";
        if (ch == '\n')
            return line;
        line += ch;
    }
}

bool wait_processed(const Server &s, std::uint64_t n, std::chrono::milliseconds limit = 5s)
{
    auto deadline = std::chrono::steady_clock::now() + limit;
    while (std::chrono::steady_clock::now() < deadline) {
        if (s.stats().samples_processed >= n)
            return true;
        std::this_thread::sleep_for(2ms);
    }
    return false;
}

ServerConfig small_config()
{
    ServerConfig c;
    c.workers = 2;
    c.queue_capacity = 1024;
    return c;
}

} // namespace

TEST(stop_before_start_and_twice_is_safe)
{
    Server s(small_config());
    s.stop();
    s.stop();
    Server t(small_config());
    t.start();
    t.stop();
    t.stop();
    CHECK(true);
}

TEST(ping_and_errors)
{
    Server s(small_config());
    s.start();
    int fd = dial(s.port());
    CHECK(fd >= 0);
    send_all(fd, "PING\n");
    std::string pong = read_line(fd);
    send_all(fd, "cpu/load 1\n");
    std::string err = read_line(fd);
    send_all(fd, "QUIT\n");
    std::string bye = read_line(fd);
    std::string eof = read_line(fd);
    ::close(fd);
    s.stop();
    CHECK_STREQ(pong.c_str(), "PONG");
    CHECK(err.rfind("ERR ", 0) == 0);
    CHECK_STREQ(bye.c_str(), "BYE");
    CHECK_STREQ(eof.c_str(), "<EOF>");
    CHECK_EQ(s.stats().parse_errors, 1);
}

TEST(samples_are_aggregated_and_reported)
{
    Server s(small_config());
    s.start();
    int fd = dial(s.port());
    send_all(fd, "cpu 1\ncpu 3\nmem 10\n");
    bool ok = wait_processed(s, 3);
    send_all(fd, "STATS\n");
    std::string l1 = read_line(fd), l2 = read_line(fd), l3 = read_line(fd);
    send_all(fd, "SERVER\n");
    std::string srv = read_line(fd);
    ::close(fd);
    s.stop();
    CHECK(ok);
    CHECK_STREQ(l1.c_str(), "metric cpu count=2 sum=4 min=1 max=3 mean=2");
    CHECK_STREQ(l2.c_str(), "metric mem count=1 sum=10 min=10 max=10 mean=10");
    CHECK_STREQ(l3.c_str(), "END");
    CHECK(srv.find("received=3 processed=3 errors=0") != std::string::npos);
}

TEST(lines_split_across_writes)
{
    Server s(small_config());
    s.start();
    int fd = dial(s.port());
    const std::string msg = "disk.io 7.5\nPI";
    for (char ch : msg) {
        send_all(fd, std::string(1, ch));
        std::this_thread::sleep_for(1ms);
    }
    send_all(fd, "NG\n");
    std::string pong = read_line(fd);
    bool ok = wait_processed(s, 1);
    ::close(fd);
    s.stop();
    CHECK_STREQ(pong.c_str(), "PONG");
    CHECK(ok);
}

TEST(many_concurrent_clients)
{
    const int C = 16, PER = 2000;
    ServerConfig cfg = small_config();
    cfg.workers = 4;
    Server s(cfg);
    s.start();
    std::vector<std::thread> ts;
    std::vector<int> ok(C, 0);
    for (int c = 0; c < C; c++)
        ts.emplace_back([&, c] {
            int fd = dial(s.port());
            if (fd < 0)
                return;
            std::string batch;
            for (int i = 0; i < PER; i++)
                batch += (i % 2 ? "total 1\n" : "client." + std::to_string(c) + " 2\n");
            ok[c] = send_all(fd, batch);
            ::close(fd);
        });
    for (auto &t : ts)
        t.join();
    bool done = wait_processed(s, static_cast<std::uint64_t>(C) * PER);
    auto snap = s.metrics().snapshot();
    ServerStats st = s.stats();
    s.stop();
    CHECK(done);
    for (int c = 0; c < C; c++)
        CHECK(ok[c]);
    CHECK_EQ(snap.size(), C + 1);
    for (const auto &m : snap) {
        if (m.name == "total")
            CHECK_EQ(m.count, static_cast<std::uint64_t>(C) * PER / 2);
        else
            CHECK(m.count == PER / 2 && m.sum == PER);
    }
    CHECK_EQ(st.connections_accepted, C);
}

TEST(backpressure_loses_nothing)
{
    ServerConfig cfg;
    cfg.workers = 1;
    cfg.queue_capacity = 8;                 // tiny queue: the I/O thread must block
    cfg.process_delay = 500us;
    Server s(cfg);
    s.start();
    int fd = dial(s.port());
    std::string batch;
    for (int i = 0; i < 400; i++)
        batch += "slow 1\n";
    bool sent = send_all(fd, batch);
    bool done = wait_processed(s, 400);
    ::close(fd);
    s.stop();
    CHECK(sent);
    CHECK(done);
    CHECK_EQ(s.stats().samples_processed, 400);
}

TEST(graceful_shutdown_drains_the_queue)
{
    ServerConfig cfg;
    cfg.workers = 1;
    cfg.queue_capacity = 100000;
    cfg.process_delay = 200us;              // 2000 samples ≈ 0.4 s of work still queued at stop()
    Server s(cfg);
    s.start();
    int fd = dial(s.port());
    std::string batch;
    for (int i = 0; i < 2000; i++)
        batch += "q " + std::to_string(i) + "\n";
    send_all(fd, batch);
    auto deadline = std::chrono::steady_clock::now() + 5s;
    while (s.stats().samples_received < 2000 && std::chrono::steady_clock::now() < deadline)
        std::this_thread::sleep_for(1ms);
    std::uint64_t processed_at_stop = s.stats().samples_processed;
    s.stop();                               // must wait for the backlog to be processed
    std::string eof = read_line(fd);
    ::close(fd);
    ServerStats st = s.stats();
    CHECK_EQ(st.samples_received, 2000);
    CHECK(processed_at_stop < 2000);        // there really was a backlog...
    CHECK_EQ(st.samples_processed, 2000);   // ...and all of it was drained
    CHECK_STREQ(eof.c_str(), "<EOF>");      // clients are disconnected on shutdown
    CHECK_EQ(st.connections_active, 0);
}

TEST(overlong_line_disconnects)
{
    ServerConfig cfg = small_config();
    cfg.max_line = 1024;
    Server s(cfg);
    s.start();
    int fd = dial(s.port());
    send_all(fd, std::string(5000, 'a'));
    std::string err = read_line(fd);
    std::string eof = read_line(fd);
    ::close(fd);
    s.stop();
    CHECK_STREQ(err.c_str(), "ERR line too long");
    CHECK_STREQ(eof.c_str(), "<EOF>");
}
