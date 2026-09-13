// ex03_spsc_ring — lock-free single-producer / single-consumer ring buffer.
//
// This is the queue between an RX thread and a worker in DPDK (rte_ring in SP/SC
// mode), in telemetry exporters, in audio drivers. No mutex, no syscalls.
//
// Why it is safe with only two atomics:
//   * ONLY the producer writes head_; ONLY the consumer writes tail_.
//   * The producer reads tail_ (may be stale → sees the ring as fuller than it is:
//     safe). The consumer reads head_ (may be stale → sees it emptier: safe).
//   * The producer stores the element BEFORE publishing the new head_, so the
//     consumer never sees a slot that isn't written yet.
//
// Performance details interviewers probe:
//   * False sharing: head_ and tail_ are written by different cores. If they share
//     a 64-byte cache line, every write invalidates the other core's cache line.
//     alignas(kCacheLine) puts them on separate lines.
//   * Capacity is a power of two → `& mask_` instead of `%`.
//   * head_/tail_ are free-running counters (never wrapped), so full is
//     `head - tail == N` and no slot is wasted.
//   * memory_order: relaxed/acquire/release are fine here because each variable
//     has a single writer; sequential consistency (the default) also works.
//
// Stretch: cache the other side's index in a local (non-atomic) copy and only
// reload it when the ring looks full/empty — removes most cross-core reads.
#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <utility>

inline constexpr std::size_t kCacheLine = 64;

template <typename T, std::size_t N>
class SpscRing {
public:
    SpscRing()
    {
        // Fails to compile for non-powers of two.
        static_assert(N >= 2 && (N & (N - 1)) == 0, "N must be a power of two");
    }

    SpscRing(const SpscRing &) = delete;
    SpscRing &operator=(const SpscRing &) = delete;

    // Producer thread only.
    bool try_push(const T &v)
    {
        const std::size_t head = head_.load(std::memory_order_relaxed);
        const std::size_t tail = tail_.load(std::memory_order_acquire);
        if (head - tail == N)
            return false; // full
        slots_[head & mask_] = v;
        head_.store(head + 1, std::memory_order_release); // publish after writing
        return true;
    }

    bool try_push(T &&v)
    {
        const std::size_t head = head_.load(std::memory_order_relaxed);
        const std::size_t tail = tail_.load(std::memory_order_acquire);
        if (head - tail == N)
            return false;
        slots_[head & mask_] = std::move(v);
        head_.store(head + 1, std::memory_order_release);
        return true;
    }

    // Consumer thread only.
    bool try_pop(T &out)
    {
        const std::size_t tail = tail_.load(std::memory_order_relaxed);
        const std::size_t head = head_.load(std::memory_order_acquire);
        if (head == tail)
            return false; // empty
        out = std::move(slots_[tail & mask_]);
        tail_.store(tail + 1, std::memory_order_release);
        return true;
    }

    // Approximate when called concurrently; exact when quiescent.
    std::size_t size_approx() const
    {
        return head_.load(std::memory_order_acquire) - tail_.load(std::memory_order_acquire);
    }

    static constexpr std::size_t capacity() { return N; }

private:
    static constexpr std::size_t mask_ = N - 1;
    alignas(kCacheLine) std::atomic<std::size_t> head_{0}; // written by producer
    alignas(kCacheLine) std::atomic<std::size_t> tail_{0}; // written by consumer
    alignas(kCacheLine) std::array<T, N> slots_{};
};
