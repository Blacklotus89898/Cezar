// ex04_lru_cache — the STL used properly: container choice, iterators, splice.
//
// Lesson: docs/cpp/03-stl.md (sections 2–5).
//
// "Design an LRU cache with O(1) get and put" is one of the most-asked coding
// interview questions. The C++ answer is two standard containers that each fix
// the other's weakness:
//
//   std::list<std::pair<K, V>>                            recency order, MRU at front
//   std::unordered_map<K, std::list<...>::iterator>       key -> node, O(1) average
//
// Why it works: std::list iterators stay valid until THAT element is erased.
// Inserting, erasing other elements, and splice() never invalidate them. So the
// map can hold iterators into the list forever. `items_.splice(items_.begin(),
// items_, it)` relinks one node to the front in O(1) with no allocation, no
// copy, and no iterator invalidation. With std::vector or std::deque as the
// recency list, every stored iterator could dangle after one insertion.
//
// Know the invalidation rules cold (lesson 03 §3 has the full table):
//   vector:          insert/push_back may reallocate -> ALL iterators invalid;
//                    otherwise those at/after the point.
//   deque:           insert at either end invalidates iterators, NOT references.
//   list/map/set:    only iterators to erased elements.
//   unordered_*:     rehash invalidates iterators, but never references/pointers.
//
// Required behaviour:
//   - put(k, v) inserts or overwrites; either way k becomes most recently used.
//     If inserting makes size() > capacity(), evict the LEAST recently used entry
//     and call on_evict(key, value) (if set) BEFORE destroying it.
//   - capacity 0: put() stores nothing (and doesn't call on_evict).
//   - get(k) returns a pointer to the value and marks k most recently used, or
//     nullptr. The pointer stays valid until that entry is evicted or erased.
//   - peek(k) is get() without touching recency. It's const.
//   - V may be move-only (std::unique_ptr). Take parameters by value and move.
//   - Never copy a V. (The tests use a type that counts copies.)
//   - Don't look up the key twice where once will do.
#pragma once

#include <cstddef>
#include <functional>
#include <list>
#include <unordered_map>
#include <utility>
#include <vector>

template <typename K, typename V, typename Hash = std::hash<K>>
class LruCache {
public:
    using EvictFn = std::function<void(const K &, V &)>;

    explicit LruCache(std::size_t capacity, EvictFn on_evict = nullptr)
        : cap_(capacity), on_evict_(std::move(on_evict))
    {
        index_.reserve(capacity);
    }

    std::size_t size() const noexcept { return items_.size(); }
    std::size_t capacity() const noexcept { return cap_; }

    V *get(const K &key)
    {
        auto it = index_.find(key);
        if (it == index_.end())
            return nullptr;
        items_.splice(items_.begin(), items_, it->second);
        return &it->second->second;
    }

    const V *peek(const K &key) const
    {
        auto it = index_.find(key);
        return it == index_.end() ? nullptr : &it->second->second;
    }

    void put(K key, V value)
    {
        if (cap_ == 0)
            return;
        auto it = index_.find(key);
        if (it != index_.end()) {
            it->second->second = std::move(value);
            items_.splice(items_.begin(), items_, it->second);
            return;
        }
        items_.emplace_front(key, std::move(value));
        try {
            index_.emplace(std::move(key), items_.begin());
        } catch (...) {
            items_.pop_front(); // keep list and map consistent
            throw;
        }
        if (items_.size() > cap_)
            evict_lru();
    }

    bool erase(const K &key)
    {
        auto it = index_.find(key);
        if (it == index_.end())
            return false;
        items_.erase(it->second);
        index_.erase(it);
        return true;
    }

    // Keys from most to least recently used. For tests and debugging.
    std::vector<K> keys() const
    {
        std::vector<K> out;
        out.reserve(items_.size());
        for (const auto &kv : items_)
            out.push_back(kv.first);
        return out;
    }

private:
    void evict_lru()
    {
        auto &victim = items_.back();
        if (on_evict_)
            on_evict_(victim.first, victim.second);
        index_.erase(victim.first);
        items_.pop_back();
    }

    std::size_t cap_;
    EvictFn on_evict_;
    std::list<std::pair<K, V>> items_;
    std::unordered_map<K, typename std::list<std::pair<K, V>>::iterator, Hash> index_;
};
