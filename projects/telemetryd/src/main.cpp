// telemetryd: the daemon (provided).
//
//   telemetryd [--bind 127.0.0.1] [--port 9000] [--workers 4] [--queue 10000]
//              [--process-delay-us 0] [--log-level info]
//
// Signal handling pattern worth knowing: block SIGINT/SIGTERM in main BEFORE creating any
// threads (new threads inherit the mask, so no worker is ever interrupted by them), then
// main just waits in sigwait(). No async signal handler, no async-signal-safety problems.
#include "log.hpp"
#include "server.hpp"

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <pthread.h>

static void usage()
{
    std::fprintf(stderr, "usage: telemetryd [--bind ADDR] [--port N] [--workers N] [--queue N]\n"
                         "                  [--process-delay-us N] [--log-level debug|info|warn|error]\n");
}

int main(int argc, char **argv)
{
    ServerConfig cfg;
    cfg.port = 9000;
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i];
        const char *v = i + 1 < argc ? argv[i + 1] : nullptr;
        if (!v) { usage(); return 2; }
        if (!std::strcmp(a, "--bind")) cfg.bind_address = v;
        else if (!std::strcmp(a, "--port")) cfg.port = static_cast<std::uint16_t>(std::atoi(v));
        else if (!std::strcmp(a, "--workers")) cfg.workers = std::strtoul(v, nullptr, 10);
        else if (!std::strcmp(a, "--queue")) cfg.queue_capacity = std::strtoul(v, nullptr, 10);
        else if (!std::strcmp(a, "--process-delay-us")) cfg.process_delay = std::chrono::microseconds(std::atol(v));
        else if (!std::strcmp(a, "--log-level")) {
            LogLevel lvl;
            if (!log_parse_level(v, &lvl)) { usage(); return 2; }
            log_set_level(lvl);
        } else { usage(); return 2; }
        i++;
    }

    sigset_t set;
    sigemptyset(&set);
    sigaddset(&set, SIGINT);
    sigaddset(&set, SIGTERM);
    pthread_sigmask(SIG_BLOCK, &set, nullptr); // before start(): threads inherit the mask

    Server server(cfg);
    try {
        server.start();
    } catch (const std::exception &e) {
        LOG_ERROR("failed to start: %s", e.what());
        return 1;
    }
    std::fprintf(stdout, "telemetryd listening on %s:%u\n", cfg.bind_address.c_str(), server.port());
    std::fflush(stdout);

    int sig = 0;
    sigwait(&set, &sig);
    LOG_INFO("received %s", sig == SIGINT ? "SIGINT" : "SIGTERM");
    server.stop();

    ServerStats s = server.stats();
    std::fprintf(stdout, "final: connections=%llu received=%llu processed=%llu errors=%llu metrics=%zu\n",
                 static_cast<unsigned long long>(s.connections_accepted),
                 static_cast<unsigned long long>(s.samples_received),
                 static_cast<unsigned long long>(s.samples_processed),
                 static_cast<unsigned long long>(s.parse_errors), server.metrics().size());
    return 0;
}
