// ex08_flat_hash_map — performance-minded C++: memory layout, probing, rehashing.
//
// Lesson: docs/cpp/05-ub-memory-performance.md (sections 6–8).
//
// std::unordered_map is a NODE-based hash table: one heap allocation per
// element and a linked list per bucket. That design was forced by its API
// (references to elements must survive a rehash, and there's a bucket
// interface), and it costs a cache miss or two on every lookup. Google's
// absl::flat_hash_map, Facebook's F14 and boost::unordered_flat_map store
// elements directly in one contiguous array instead, and routinely run 2–5x
// faster. This exercise is the textbook version of that idea:
//
//   OPEN ADDRESSING with LINEAR PROBING.
//     slot = hash(key) & (capacity - 1)    capacity is a power of two, so
//                                          `& mask` replaces the slower `%`
//     occupied by a different key? try slot+1, slot+2, ... (wrapping around)
//
//   ctrl_[i]   one byte per slot: kEmpty, kDeleted or kFull. Scanning metadata
//              bytes is cheap, and the real SwissTable does it 16 at a time with SIMD.
//   slots_[i]  std::optional<std::pair<K, V>>. A value lives here iff ctrl_[i] == kFull.
//
//   TOMBSTONES. erase() can't just mark a slot empty: a later key that probed
//   PAST this slot would become unreachable, because lookups stop at the first
//   empty slot. So erase marks it kDeleted. Lookups skip tombstones. Inserts may
//   reuse the first tombstone they passed, but only after confirming the key
//   isn't further along the chain.
//
//   LOAD FACTOR. Keep (full + deleted) / capacity <= 3/4 (SwissTable goes to
//   7/8). When an insert would exceed it, rehash: double the capacity if the
//   LIVE elements fill more than half the table, otherwise rehash at the same
//   size. Either way every tombstone is thrown away, which is why heavy
//   insert/erase churn doesn't degrade forever.
//
//   HASH QUALITY. With a power-of-two mask only the LOW bits of the hash matter,
//   and std::hash<int> is the identity on libstdc++. Keys 16, 32, 48... all land
//   in slot 0 of a 16-slot table. So mix the bits first (mix() is provided).
//
// Required behaviour:
//   - capacity() is 0 until the first insert, then a power of two >= 8.
//   - insert(k, v) does NOT overwrite; it returns false if k is present.
//   - operator[] default-constructs the value if the key is missing.
//   - find() returns a pointer or nullptr. Pointers are invalidated by any
//     rehash (unlike std::unordered_map!), so say so in the interview.
//   - reserve(n): afterwards, n live elements fit without a rehash.
//   - erase + insert churn at a steady size must not grow capacity forever and
//     must never loop forever: there must always be at least one kEmpty slot.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

template <typename K, typename V, typename Hash = std::hash<K>>
class FlatHashMap {
public:
    FlatHashMap() = default;

    std::size_t size() const noexcept { return size_; }
    bool empty() const noexcept { return size_ == 0; }
    std::size_t capacity() const noexcept { return ctrl_.size(); }

    bool insert(K key, V value)
    {
        grow_if_needed();
        auto [idx, found] = find_or_prepare(key);
        if (found)
            return false;
        occupy(idx, std::move(key), std::move(value));
        return true;
    }

    V &operator[](const K &key)
    {
        grow_if_needed();
        auto [idx, found] = find_or_prepare(key);
        if (!found)
            occupy(idx, key, V{});
        return slots_[idx]->second;
    }

    V *find(const K &key)
    {
        std::size_t idx = lookup(key);
        return idx == kNotFound ? nullptr : &slots_[idx]->second;
    }
    const V *find(const K &key) const
    {
        std::size_t idx = lookup(key);
        return idx == kNotFound ? nullptr : &slots_[idx]->second;
    }
    bool contains(const K &key) const { return lookup(key) != kNotFound; }

    bool erase(const K &key)
    {
        std::size_t idx = lookup(key);
        if (idx == kNotFound)
            return false;
        slots_[idx].reset();
        ctrl_[idx] = kDeleted;
        --size_;
        ++tombstones_;
        return true;
    }

    void reserve(std::size_t n)
    {
        std::size_t cap = kMinCapacity;
        while (n * 4 > cap * 3)
            cap *= 2;
        if (cap > capacity())
            rehash(cap);
    }

    void clear()
    {
        for (auto &s : slots_)
            s.reset();
        std::fill(ctrl_.begin(), ctrl_.end(), kEmpty);
        size_ = tombstones_ = 0;
    }

    // Calls fn(const K&, V&) for every element, in slot order.
    template <typename Fn>
    void for_each(Fn &&fn)
    {
        for (std::size_t i = 0; i < ctrl_.size(); ++i)
            if (ctrl_[i] == kFull)
                fn(static_cast<const K &>(slots_[i]->first), slots_[i]->second);
    }

    // Longest probe sequence length among live keys (1 == found in home slot).
    std::size_t max_probe_length() const
    {
        std::size_t worst = 0;
        for (std::size_t i = 0; i < ctrl_.size(); ++i) {
            if (ctrl_[i] != kFull)
                continue;
            std::size_t home = bucket(slots_[i]->first);
            worst = std::max(worst, ((i - home) & mask()) + 1);
        }
        return worst;
    }

private:
    enum Ctrl : std::uint8_t { kEmpty, kDeleted, kFull };
    static constexpr std::size_t kMinCapacity = 8;
    static constexpr std::size_t kNotFound = static_cast<std::size_t>(-1);

    // Final mixer from MurmurHash3 / splitmix64: every input bit affects every output bit.
    static std::uint64_t mix(std::uint64_t h) noexcept
    {
        h ^= h >> 33;
        h *= 0xff51afd7ed558ccdULL;
        h ^= h >> 33;
        h *= 0xc4ceb9fe1a85ec53ULL;
        h ^= h >> 33;
        return h;
    }

    std::size_t mask() const noexcept { return ctrl_.size() - 1; }
    std::size_t bucket(const K &key) const { return static_cast<std::size_t>(mix(hash_(key))) & mask(); }

    // Index of key's slot, or kNotFound.
    std::size_t lookup(const K &key) const
    {
        if (ctrl_.empty())
            return kNotFound;
        for (std::size_t i = bucket(key);; i = (i + 1) & mask()) {
            if (ctrl_[i] == kEmpty)
                return kNotFound;
            if (ctrl_[i] == kFull && slots_[i]->first == key)
                return i;
        }
    }

    // {index of key, true} if present; else {slot to insert into, false}.
    // Precondition: capacity() > 0 and at least one kEmpty slot exists.
    std::pair<std::size_t, bool> find_or_prepare(const K &key) const
    {
        std::size_t first_tomb = kNotFound;
        for (std::size_t i = bucket(key);; i = (i + 1) & mask()) {
            if (ctrl_[i] == kEmpty)
                return {first_tomb != kNotFound ? first_tomb : i, false};
            if (ctrl_[i] == kDeleted) {
                if (first_tomb == kNotFound)
                    first_tomb = i;
            } else if (slots_[i]->first == key) {
                return {i, true};
            }
        }
    }

    template <typename KK, typename VV>
    void occupy(std::size_t idx, KK &&key, VV &&value)
    {
        slots_[idx].emplace(std::forward<KK>(key), std::forward<VV>(value));
        if (ctrl_[idx] == kDeleted)
            --tombstones_;
        ctrl_[idx] = kFull;
        ++size_;
    }

    // Make room for one more insert.
    void grow_if_needed()
    {
        if (ctrl_.empty()) {
            rehash(kMinCapacity);
            return;
        }
        if ((size_ + tombstones_ + 1) * 4 > capacity() * 3) {
            std::size_t cap = capacity();
            if ((size_ + 1) * 2 > cap) // live elements alone fill over half: grow
                cap *= 2;
            rehash(cap); // otherwise same size: this just drops the tombstones
        }
    }

    void rehash(std::size_t new_cap)
    {
        std::vector<Ctrl> old_ctrl(new_cap, kEmpty);
        std::vector<std::optional<std::pair<K, V>>> old_slots(new_cap);
        old_ctrl.swap(ctrl_);
        old_slots.swap(slots_);
        size_ = tombstones_ = 0;
        for (std::size_t i = 0; i < old_ctrl.size(); ++i) {
            if (old_ctrl[i] != kFull)
                continue;
            auto &kv = *old_slots[i];
            std::size_t j = bucket(kv.first);
            while (ctrl_[j] != kEmpty)
                j = (j + 1) & mask();
            occupy(j, std::move(kv.first), std::move(kv.second));
        }
    }

    std::vector<Ctrl> ctrl_;
    std::vector<std::optional<std::pair<K, V>>> slots_;
    std::size_t size_ = 0;
    std::size_t tombstones_ = 0;
    Hash hash_{};
};
