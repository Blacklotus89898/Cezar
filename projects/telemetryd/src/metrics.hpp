// MetricsStore: thread-safe aggregation of samples by metric name.
//
// Many worker threads call record() concurrently. One global mutex would work, but then every
// worker serialises on it and adding workers stops helping (measure it with the benchmark!).
// So the store is SHARDED: kShards independent {mutex, hash map} pairs, and a name always maps
// to the same shard (std::hash % kShards). Different metrics usually take different locks.
//
// Talking points: lock granularity vs. contention, why a per-shard alignas(64) helps, and what
// you'd do next (per-thread maps merged on snapshot, or lock-free counters).
#pragma once

#include <array>
#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

struct MetricSnapshot {
    std::string name;
    std::uint64_t count = 0;
    double sum = 0, min = 0, max = 0;
    double mean() const { return count ? sum / static_cast<double>(count) : 0.0; }
};

class MetricsStore {
public:
    static constexpr std::size_t kShards = 16;

    // Thread-safe. Updates count, sum, min, max for `name`.
    void record(const std::string &name, double value);

    // Thread-safe. All metrics, sorted by name.
    std::vector<MetricSnapshot> snapshot() const;

    // Thread-safe. Number of distinct metric names.
    std::size_t size() const;

private:
    struct Agg {
        std::uint64_t count = 0;
        double sum = 0, min = 0, max = 0;
    };
    struct alignas(64) Shard {
        mutable std::mutex mu;
        std::unordered_map<std::string, Agg> map;
    };
    std::array<Shard, kShards> shards_;
};
