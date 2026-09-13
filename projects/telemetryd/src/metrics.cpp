#include "metrics.hpp"

#include <algorithm>
#include <functional>

void MetricsStore::record(const std::string &name, double value)
{
    Shard &sh = shards_[std::hash<std::string>{}(name) % kShards];
    std::lock_guard<std::mutex> lk(sh.mu);
    Agg &a = sh.map[name]; // default-constructs on first sight
    if (a.count == 0) {
        a.min = a.max = value;
    } else {
        a.min = std::min(a.min, value);
        a.max = std::max(a.max, value);
    }
    a.count++;
    a.sum += value;
}

std::vector<MetricSnapshot> MetricsStore::snapshot() const
{
    std::vector<MetricSnapshot> out;
    for (const Shard &sh : shards_) {
        std::lock_guard<std::mutex> lk(sh.mu); // one shard at a time: never hold two locks
        for (const auto &[name, a] : sh.map)
            out.push_back(MetricSnapshot{name, a.count, a.sum, a.min, a.max});
    }
    std::sort(out.begin(), out.end(), [](const MetricSnapshot &x, const MetricSnapshot &y) { return x.name < y.name; });
    return out;
}

std::size_t MetricsStore::size() const
{
    std::size_t n = 0;
    for (const Shard &sh : shards_) {
        std::lock_guard<std::mutex> lk(sh.mu);
        n += sh.map.size();
    }
    return n;
}
