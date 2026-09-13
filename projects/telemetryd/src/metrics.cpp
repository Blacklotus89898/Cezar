#include "metrics.hpp"

#include <algorithm>
#include <functional>

void MetricsStore::record(const std::string &name, double value)
{
    // TODO: pick the shard with std::hash<std::string>{}(name) % kShards, lock it, update the Agg.
    //       The first sample of a metric sets min and max.
    (void)name;
    (void)value;
}

std::vector<MetricSnapshot> MetricsStore::snapshot() const
{
    std::vector<MetricSnapshot> out;
    // TODO: copy every shard's entries (locking one shard at a time), then sort by name.
    return out;
}

std::size_t MetricsStore::size() const
{
    std::size_t n = 0;
    // TODO
    return n;
}
