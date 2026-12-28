#pragma once

#include <algorithm>
#include <cstdint>
#include <limits>
#include <unordered_map>
#include <vector>

namespace wb_slab {

constexpr uint64_t kSlabShift = 16;
constexpr uint64_t kSlabSize = 1ull << kSlabShift;
constexpr uint64_t kPageShift = 12;
constexpr uint32_t kPagesPerSlab = 16;

struct Key {
    uint64_t pool_lo = 0;
    uint64_t chunk_id = 0;
    bool operator==(const Key& o) const { return pool_lo == o.pool_lo && chunk_id == o.chunk_id; }
};

struct KeyHash {
    size_t operator()(const Key& k) const {
        uint64_t h = k.pool_lo ^ (k.chunk_id * 0x9e3779b97f4a7c15ull);
        h ^= h >> 30;
        h *= 0xbf58476d1ce4e5b9ull;
        h ^= h >> 27;
        h *= 0x94d049bb133111ebull;
        h ^= h >> 31;
        return static_cast<size_t>(h);
    }
};

struct Slot {
    Key key{};
    bool used = false;
    uint16_t known = 0;
    uint64_t gen = 1;
    uint64_t last_use = 0;
    uint64_t last_value = 0;
    uint64_t last_batch = 0;
};

struct AcquireResult {
    int32_t slot = -1;
    uint64_t slab_offset = 0;
    uint64_t gen = 0;
    bool reused = false;
};

class Cache {
public:
    explicit Cache(uint32_t slot_count = 512) : slots_(slot_count) {
        map_.reserve(static_cast<size_t>(slot_count) * 2u);
    }

    uint32_t capacity() const { return static_cast<uint32_t>(slots_.size()); }
    uint32_t active() const { return static_cast<uint32_t>(map_.size()); }
    uint64_t evictions() const { return evictions_; }
    uint64_t misses_busy() const { return misses_busy_; }

    AcquireResult acquire(uint64_t pool_lo, uint64_t guest_addr, uint64_t rec_value, uint64_t completed, uint64_t batch_seq = 0) {
        if (slots_.empty()) return {};
        const Key key{pool_lo, guest_addr >> kSlabShift};
        if (auto it = map_.find(key); it != map_.end()) {
            Slot& s = slots_[it->second];
            s.last_use = ++clock_;
            s.last_value = std::max(s.last_value, rec_value);
            if (batch_seq) s.last_batch = batch_seq;
            return {static_cast<int32_t>(it->second), static_cast<uint64_t>(it->second) << kSlabShift, s.gen, false};
        }
        int32_t chosen = -1;
        uint64_t oldest = std::numeric_limits<uint64_t>::max();
        for (uint32_t i = 0; i < slots_.size(); ++i) {
            if (!slots_[i].used) {
                chosen = static_cast<int32_t>(i);
                break;
            }
            if (batch_seq && slots_[i].last_batch == batch_seq) continue;
            if (slots_[i].last_value <= completed && slots_[i].last_use < oldest) {
                oldest = slots_[i].last_use;
                chosen = static_cast<int32_t>(i);
            }
        }
        if (chosen < 0) {
            ++misses_busy_;
            return {};
        }
        Slot& s = slots_[static_cast<uint32_t>(chosen)];
        const bool was_used = s.used;
        if (was_used) {
            map_.erase(s.key);
            ++evictions_;
        }
        s.key = key;
        s.used = true;
        s.known = 0;
        s.gen = ++next_gen_;
        s.last_use = ++clock_;
        s.last_value = rec_value;
        s.last_batch = batch_seq;
        map_[key] = static_cast<uint32_t>(chosen);
        return {chosen, static_cast<uint64_t>(chosen) << kSlabShift, s.gen, was_used};
    }

    bool lookup_and_pin(uint64_t pool_lo, uint64_t guest_addr, uint64_t pin_value, uint64_t& out_offset, uint64_t& out_gen) {
        const Key key{pool_lo, guest_addr >> kSlabShift};
        auto it = map_.find(key);
        if (it == map_.end()) return false;
        Slot& s = slots_[it->second];
        s.last_use = ++clock_;
        s.last_value = std::max(s.last_value, pin_value);
        out_offset = static_cast<uint64_t>(it->second) << kSlabShift;
        out_gen = s.gen;
        return true;
    }

    bool lookup_and_pin_gen(uint64_t pool_lo, uint64_t guest_addr, uint64_t expected_gen, uint64_t pin_value, uint64_t& out_offset) {
        if (!expected_gen) return false;
        const Key key{pool_lo, guest_addr >> kSlabShift};
        auto it = map_.find(key);
        if (it == map_.end()) return false;
        Slot& s = slots_[it->second];
        if (!s.used || s.gen != expected_gen) return false;
        s.last_use = ++clock_;
        s.last_value = std::max(s.last_value, pin_value);
        out_offset = static_cast<uint64_t>(it->second) << kSlabShift;
        return true;
    }

    uint64_t slot_gen(uint64_t pool_lo, uint64_t guest_addr) const {
        const Key key{pool_lo, guest_addr >> kSlabShift};
        auto it = map_.find(key);
        return it == map_.end() ? 0 : slots_[it->second].gen;
    }

    bool page_known(int32_t slot, uint64_t guest_addr) const {
        if (slot < 0 || static_cast<uint32_t>(slot) >= slots_.size()) return false;
        const uint32_t pg = static_cast<uint32_t>((guest_addr >> kPageShift) & (kPagesPerSlab - 1));
        return (slots_[static_cast<uint32_t>(slot)].known & (1u << pg)) != 0;
    }

    void mark_page_known(int32_t slot, uint64_t guest_addr) {
        if (slot < 0 || static_cast<uint32_t>(slot) >= slots_.size()) return;
        const uint32_t pg = static_cast<uint32_t>((guest_addr >> kPageShift) & (kPagesPerSlab - 1));
        slots_[static_cast<uint32_t>(slot)].known |= static_cast<uint16_t>(1u << pg);
    }

    bool forget_page(uint64_t pool_lo, uint64_t guest_addr) {
        const Key key{pool_lo, guest_addr >> kSlabShift};
        auto it = map_.find(key);
        if (it == map_.end()) return false;
        const uint32_t pg = static_cast<uint32_t>((guest_addr >> kPageShift) & (kPagesPerSlab - 1));
        const uint16_t bit = static_cast<uint16_t>(1u << pg);
        Slot& s = slots_[it->second];
        const bool was = (s.known & bit) != 0;
        s.known &= static_cast<uint16_t>(~bit);
        return was;
    }

    void forget_range(uint64_t pool_lo, uint64_t guest_lo, uint64_t len) {
        if (!len) return;
        const uint64_t max_u64 = std::numeric_limits<uint64_t>::max();
        const uint64_t end_inc = guest_lo + std::min<uint64_t>(len - 1, max_u64 - guest_lo);
        const uint64_t first = guest_lo >> kSlabShift;
        const uint64_t last = end_inc >> kSlabShift;
        if (last - first > 256) {
            for (Slot& s : slots_) {
                if (!s.used || s.key.pool_lo != pool_lo) continue;
                if (s.key.chunk_id < first || s.key.chunk_id > last) continue;
                const uint64_t slo = s.key.chunk_id << kSlabShift;
                const uint64_t shi_inc = slo + (kSlabSize - 1);
                const uint64_t a = std::max(guest_lo, slo);
                const uint64_t b_inc = std::min(end_inc, shi_inc);
                if (b_inc < a) continue;
                for (uint64_t pg = a >> kPageShift; pg <= b_inc >> kPageShift; ++pg)
                    s.known &= static_cast<uint16_t>(~(1u << (pg & (kPagesPerSlab - 1))));
            }
            return;
        }
        for (uint64_t cid = first; cid <= last; ++cid) {
            auto it = map_.find({pool_lo, cid});
            if (it == map_.end()) continue;
            const uint64_t slo = cid << kSlabShift;
            const uint64_t shi_inc = slo + (kSlabSize - 1);
            const uint64_t a = std::max(guest_lo, slo);
            const uint64_t b_inc = std::min(end_inc, shi_inc);
            if (b_inc < a) continue;
            Slot& s = slots_[it->second];
            for (uint64_t pg = a >> kPageShift; pg <= b_inc >> kPageShift; ++pg)
                s.known &= static_cast<uint16_t>(~(1u << (pg & (kPagesPerSlab - 1))));
        }
    }

    void forget_all_known() {
        for (Slot& s : slots_) s.known = 0;
    }

    void clear_pool(uint64_t pool_lo) {
        for (auto it = map_.begin(); it != map_.end();) {
            if (it->first.pool_lo == pool_lo) {
                Slot& s = slots_[it->second];
                s.known = 0;
                s.gen = ++next_gen_;
                if (s.last_value == 0) {
                    s.used = false;
                    s.key = {};
                    it = map_.erase(it);
                    continue;
                }
            }
            ++it;
        }
    }

    void reset_all() {
        map_.clear();
        for (Slot& s : slots_) s = {};
        clock_ = 0;
        ++next_gen_;
        evictions_ = 0;
        misses_busy_ = 0;
    }

private:
    std::vector<Slot> slots_;
    std::unordered_map<Key, uint32_t, KeyHash> map_;
    uint64_t clock_ = 0;
    uint64_t next_gen_ = 1;
    uint64_t evictions_ = 0;
    uint64_t misses_busy_ = 0;
};

}
