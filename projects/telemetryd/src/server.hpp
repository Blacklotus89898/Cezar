// Server: one I/O thread (epoll) + a bounded queue + N worker threads.
//
//          TCP clients (many)
//              │  │  │
//        ┌─────▼──▼──▼──────────────────────────────┐
//        │ I/O thread: epoll_wait                   │  accept, read, split lines, parse,
//        │  listen fd · client fds · stop eventfd   │  answer PING/STATS/SERVER/QUIT/ERR
//        └─────────────┬────────────────────────────┘
//                      │ push(Sample)  (blocks when full → TCP backpressure)
//               ┌──────▼───────┐
//               │ BoundedQueue │
//               └──┬───┬───┬───┘
//            pop() │   │   │
//             ┌────▼┐┌─▼──┐┌▼───┐
//             │ W1  ││ W2 ││ Wn │   worker threads: record into MetricsStore
//             └──┬──┘└─┬──┘└─┬──┘
//                └─────┼─────┘
//               ┌──────▼───────┐
//               │ MetricsStore │   sharded mutexes
//               └──────────────┘
//
// Lifecycle:
//   start(): bind + listen + epoll + eventfd, then spawn the I/O thread and the workers.
//   stop():  thread-safe and idempotent. Writes to the eventfd. The I/O thread wakes, stops
//            accepting, closes every client, and CLOSES THE QUEUE. Workers drain what's left
//            and exit. stop() joins everything. So every sample that was accepted gets processed.
#pragma once

#include "bounded_queue.hpp"
#include "metrics.hpp"
#include "protocol.hpp"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <vector>

struct ServerConfig {
    std::string bind_address = "127.0.0.1";
    std::uint16_t port = 0;                    // 0 = pick a free port (see port())
    std::size_t workers = 4;
    std::size_t queue_capacity = 10000;
    std::size_t max_line = 4096;               // longer lines → "ERR line too long" + disconnect
    std::chrono::microseconds process_delay{0}; // simulate expensive per-sample work (tests/benchmarks)
};

struct ServerStats {
    std::uint64_t connections_accepted = 0;
    std::uint64_t connections_active = 0;
    std::uint64_t samples_received = 0;   // successfully pushed into the queue
    std::uint64_t samples_processed = 0;  // recorded by a worker
    std::uint64_t parse_errors = 0;
    std::size_t queue_depth = 0;
};

class Server {
public:
    explicit Server(ServerConfig cfg);
    ~Server();
    Server(const Server &) = delete;
    Server &operator=(const Server &) = delete;

    void start();              // throws std::system_error on socket/epoll failures
    void stop();               // graceful; safe to call twice, from any thread, or before start()
    std::uint16_t port() const { return port_; }
    ServerStats stats() const; // thread-safe
    const MetricsStore &metrics() const { return metrics_; }

private:
    struct Conn {
        int fd = -1;
        std::string in;   // bytes received, not yet split into lines
        std::string out;  // bytes to send, not yet accepted by the kernel
        bool closing = false; // QUIT or protocol violation: close after flushing
    };

    void io_loop();                                   // runs on io_thread_
    void worker_loop();                               // runs on each worker thread
    void accept_clients();
    bool on_readable(Conn &c);                        // false → close the connection
    bool flush(Conn &c);                              // false → close the connection
    void handle_line(Conn &c, std::string_view line);
    void close_conn(int fd);
    std::string format_stats() const;
    std::string format_server_stats() const;

    ServerConfig cfg_;
    int listen_fd_ = -1, epoll_fd_ = -1, stop_fd_ = -1;
    std::uint16_t port_ = 0;

    BoundedQueue<Sample> queue_;
    MetricsStore metrics_;
    std::thread io_thread_;
    std::vector<std::thread> workers_;
    std::unordered_map<int, std::unique_ptr<Conn>> conns_; // touched only by the I/O thread

    std::atomic<std::uint64_t> accepted_{0}, active_{0}, received_{0}, processed_{0}, errors_{0};
    std::mutex lifecycle_mu_;
    bool started_ = false, stopped_ = false;
};
