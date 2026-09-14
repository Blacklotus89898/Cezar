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
        // TODO: grow_if_needed(); find_or_prepare(key); if not found, occupy().
        (void)key;
        (void)value;
        return false;
    }

    V &operator[](const K &key)
    {
        // TODO: like insert, with V{} when missing. Return the stored value.
        (void)key;
        static V dummy{};
        return dummy;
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
        // TODO: lookup; destroy the value; mark kDeleted (NOT kEmpty); update counts.
        (void)key;
        return false;
    }

    void reserve(std::size_t n)
    {
        // TODO: smallest power of two >= kMinCapacity with n / cap <= 3/4; rehash if bigger.
        (void)n;
    }

    void clear()
    {
        // TODO: destroy all values, reset ctrl bytes to kEmpty, keep capacity.
    }

    // Calls fn(const K&, V&) for every element, in slot order.
    template <typename Fn>
    void for_each(Fn &&fn)
    {
        // TODO
        (void)fn;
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

    // TODO: mix the hash before masking.
    std::size_t bucket(const K &key) const { return static_cast<std::size_t>(hash_(key)) & mask(); }

    // Index of key's slot, or kNotFound.
    std::size_t lookup(const K &key) const
    {
        // TODO: empty table -> kNotFound. Probe from bucket(key): stop at kEmpty,
        //       skip kDeleted, compare keys at kFull.
        (void)key;
        return kNotFound;
    }

    // {index of key, true} if present; else {slot to insert into, false}.
    // Precondition: capacity() > 0 and at least one kEmpty slot exists.
    std::pair<std::size_t, bool> find_or_prepare(const K &key) const
    {
        // TODO: probe like lookup(), remembering the FIRST tombstone seen. If you
        //       reach kEmpty, the key is absent: return the tombstone if any, else
        //       the empty slot.
        (void)key;
        return {0, false};
    }

    template <typename KK, typename VV>
    void occupy(std::size_t idx, KK &&key, VV &&value)
    {
        // TODO: emplace into slots_[idx]; fix up tombstones_/size_; mark kFull.
        (void)idx;
        (void)key;
        (void)value;
    }

    // Make room for one more insert.
    void grow_if_needed()
    {
        // TODO: empty -> rehash(kMinCapacity).
        //       (size_ + tombstones_ + 1) > 3/4 capacity -> rehash: double if live
        //       elements fill more than half, else same size (drops tombstones).
    }

    void rehash(std::size_t new_cap)
    {
        // TODO: swap in fresh vectors of new_cap, then re-place every kFull element
        //       by probing from its new bucket.
        (void)new_cap;
    }

    std::vector<Ctrl> ctrl_;
    std::vector<std::optional<std::pair<K, V>>> slots_;
    std::size_t size_ = 0;
    std::size_t tombstones_ = 0;
    Hash hash_{};
};
