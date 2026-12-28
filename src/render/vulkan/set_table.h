// src/render/vulkan/set_table.h -- the descriptor sets of one frame slot by their contents (draw.cpp),
// with no Vulkan header (tests/unit/vulkan_set_table_test.cpp).
//
// NOT RETAIL (a cache-locality change, docs/extensions/handins/CACHE_PIPE.md). A set's key is 600 to
// 1,000 bytes. The tables this replaces were a map node, a bucket's heap block and the wide key per
// lookup (or a walk over the wide keys), and freed every node at the start of every frame. Here a lookup
// probes 16-byte slots {hash, entry, generation} and reads a wide key only where the whole hash matches;
// the caller still compares the whole key there, so the entry found is the one a compare against every
// key would find. Clear keeps the storage: the next frame of the slot fills the same memory.
//
// One thread at a time, like the maps it replaces (the recording thread owns the frame slot).
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

namespace VideoVulkan {

// A running hash of a key's 8-byte words.
struct WordHash {
    uint64_t value = 1469598103934665603ull;

    void Add(uint64_t word) {
        value ^= word;
        value *= 0x9E3779B97F4A7C15ull;
        value ^= value >> 32;
    }
    // `bytes` (a multiple of 8) from `p`.
    void AddWords(const void* p, size_t bytes) {
        const auto* const at = static_cast<const unsigned char*>(p);
        for (size_t i = 0; i + sizeof(uint64_t) <= bytes; i += sizeof(uint64_t)) {
            uint64_t word;
            std::memcpy(&word, at + i, sizeof(word));
            Add(word);
        }
    }
};

// Key and Set are plain values. Gen is the slots' generation type (the test narrows it to reach the wrap).
template <class Key, class Set, class Gen = uint32_t>
class SetTable {
public:
    // The entry under `hash` whose key `same(key)` accepts, or -1. The keys are distinct (the caller
    // adds a key only after a miss), so at most one is accepted.
    template <class Same>
    int32_t Find(uint64_t hash, const Same& same) const {
        if (slots_.empty()) return -1;
        const size_t mask = slots_.size() - 1;
        for (size_t i = Start(hash) & mask; slots_[i].gen == gen_; i = (i + 1) & mask) {
            if (slots_[i].hash != hash) continue;
            const uint32_t entry = slots_[i].entry;
            if (same(entries_[entry].first)) return static_cast<int32_t>(entry);
        }
        return -1;
    }
    // A key Find did not find under `hash`; returns its entry.
    int32_t Add(uint64_t hash, const Key& key, const Set& set) {
        const uint32_t entry = static_cast<uint32_t>(entries_.size());
        if ((entries_.size() + 1) * 2 > slots_.size()) Grow();
        entries_.emplace_back(key, set);
        Place(Slot{ hash, entry, gen_ });
        return static_cast<int32_t>(entry);
    }
    const Key& KeyAt(int32_t entry) const { return entries_[static_cast<size_t>(entry)].first; }
    const Set& SetAt(int32_t entry) const { return entries_[static_cast<size_t>(entry)].second; }
    size_t Size() const { return entries_.size(); }

    // Every entry dropped, the storage kept.
    void Clear() {
        entries_.clear();
        ++gen_;
        if (gen_ == 0) {   // wrapped: clear once
            for (Slot& s : slots_) s.gen = 0;
            gen_ = 1;
        }
    }
    // Every entry dropped and the storage freed.
    void Free() {
        std::vector<std::pair<Key, Set>>().swap(entries_);
        std::vector<Slot>().swap(slots_);
        gen_ = 1;
    }

private:
    struct Slot {
        uint64_t hash = 0;
        uint32_t entry = 0;
        Gen gen = 0;   // == gen_: in use
    };
    static size_t Start(uint64_t hash) { return static_cast<size_t>(hash >> 7); }

    void Place(const Slot& slot) {
        const size_t mask = slots_.size() - 1;
        size_t i = Start(slot.hash) & mask;
        while (slots_[i].gen == gen_) i = (i + 1) & mask;
        slots_[i] = slot;
    }
    void Grow() {
        std::vector<Slot> old(slots_.empty() ? kFirstSlots : slots_.size() * 2);
        old.swap(slots_);
        for (const Slot& s : old) {
            if (s.gen == gen_) Place(s);
        }
    }

    static constexpr size_t kFirstSlots = 64;

    std::vector<std::pair<Key, Set>> entries_;   // in the order they were made
    std::vector<Slot> slots_;                    // a power of two, at most half in use
    Gen gen_ = 1;
};

}  // namespace VideoVulkan
