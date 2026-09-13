// telemetry_bench: load generator (provided).
//
//   telemetry_bench [--host 127.0.0.1] [--port 9000] [--clients 8] [--samples 200000]
//                   [--metrics 100] [--batch 256]
//
// Each client thread opens a TCP connection and sends `samples` lines in writes of `batch`
// lines. Meanwhile a probe connection measures PING round-trip latency under load. After
// all clients finish, it polls SERVER until processed == received, then reports:
//   send throughput (samples/s accepted by the server), end-to-end throughput (processed/s),
//   and PING latency p50/p99/max.
#include <algorithm>
#include <arpa/inet.h>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <string>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#include <vector>

using Clock = std::chrono::steady_clock;

static int dial(const char *host, int port)
{
    int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_port = htons(static_cast<uint16_t>(port));
    ::inet_pton(AF_INET, host, &a.sin_addr);
    int one = 1;
    ::setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    if (::connect(fd, reinterpret_cast<sockaddr *>(&a), sizeof a) < 0) {
        std::perror("connect");
        std::exit(1);
    }
    return fd;
}

static bool send_all(int fd, const std::string &s)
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

static std::string read_line(int fd)
{
    std::string line;
    char ch;
    while (::recv(fd, &ch, 1, 0) == 1) {
        if (ch == '\n')
            return line;
        line += ch;
    }
    return line;
}

static unsigned long long field(const std::string &line, const char *key)
{
    std::size_t p = line.find(key);
    return p == std::string::npos ? 0 : std::strtoull(line.c_str() + p + std::strlen(key), nullptr, 10);
}

int main(int argc, char **argv)
{
    const char *host = "127.0.0.1";
    int port = 9000, clients = 8, metrics = 100, batch = 256;
    long samples = 200000;
    for (int i = 1; i + 1 < argc; i += 2) {
        if (!std::strcmp(argv[i], "--host")) host = argv[i + 1];
        else if (!std::strcmp(argv[i], "--port")) port = std::atoi(argv[i + 1]);
        else if (!std::strcmp(argv[i], "--clients")) clients = std::atoi(argv[i + 1]);
        else if (!std::strcmp(argv[i], "--samples")) samples = std::atol(argv[i + 1]);
        else if (!std::strcmp(argv[i], "--metrics")) metrics = std::atoi(argv[i + 1]);
        else if (!std::strcmp(argv[i], "--batch")) batch = std::atoi(argv[i + 1]);
    }

    int ctl = dial(host, port);
    send_all(ctl, "SERVER\n");
    unsigned long long base_processed = field(read_line(ctl), "processed=");

    std::atomic<bool> done{false};
    std::vector<double> rtts;
    std::thread probe([&] {
        int fd = dial(host, port);
        while (!done.load()) {
            auto t0 = Clock::now();
            send_all(fd, "PING\n");
            read_line(fd);
            rtts.push_back(std::chrono::duration<double, std::micro>(Clock::now() - t0).count());
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        ::close(fd);
    });

    auto t0 = Clock::now();
    std::vector<std::thread> ts;
    for (int c = 0; c < clients; c++) {
        ts.emplace_back([&, c] {
            int fd = dial(host, port);
            std::string buf;
            char line[64];
            for (long i = 0; i < samples; i++) {
                int len = std::snprintf(line, sizeof line, "bench.m%d %ld\n", static_cast<int>((c * 7919 + i) % metrics), i % 1000);
                buf.append(line, static_cast<std::size_t>(len));
                if ((i + 1) % batch == 0 || i + 1 == samples) {
                    if (!send_all(fd, buf)) {
                        std::fprintf(stderr, "client %d: send failed\n", c);
                        break;
                    }
                    buf.clear();
                }
            }
            ::close(fd);
        });
    }
    for (auto &t : ts)
        t.join();
    double send_secs = std::chrono::duration<double>(Clock::now() - t0).count();

    unsigned long long total = static_cast<unsigned long long>(clients) * static_cast<unsigned long long>(samples);
    unsigned long long processed = 0;
    for (int tries = 0; tries < 60000; tries++) {
        send_all(ctl, "SERVER\n");
        processed = field(read_line(ctl), "processed=") - base_processed;
        if (processed >= total)
            break;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    double e2e_secs = std::chrono::duration<double>(Clock::now() - t0).count();
    done = true;
    probe.join();
    ::close(ctl);

    std::sort(rtts.begin(), rtts.end());
    auto pct = [&](double p) { return rtts.empty() ? 0.0 : rtts[std::min(rtts.size() - 1, static_cast<std::size_t>(p * rtts.size()))]; };
    std::printf("clients=%d samples=%llu  send: %.0f samples/s  end-to-end: %.0f samples/s  processed=%llu  "
                "ping p50=%.0fus p99=%.0fus max=%.0fus (n=%zu)\n",
                clients, total, total / send_secs, processed / e2e_secs, processed, pct(0.50), pct(0.99),
                rtts.empty() ? 0.0 : rtts.back(), rtts.size());
    return processed >= total ? 0 : 1;
}
