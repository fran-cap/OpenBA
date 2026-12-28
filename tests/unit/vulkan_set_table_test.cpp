// ============================================================================
// tests/unit/vulkan_set_table_test.cpp -- src/render/vulkan/set_table.h: the descriptor sets of a frame
// slot by their contents
// ============================================================================
// draw.cpp needs a device, so the lookup is tested here on keys of its shape. The reference is what it
// replaced: a hash map of buckets of (whole key, set), and for the vertex sets a walk over the whole keys.
// Both answer "the set made for these exact contents since the last clear, or none", and so must the table,
// for any hash, a constant one included. Runs on any host (no device).
// ============================================================================
#include "unit.h"
#include "render/vulkan/set_table.h"

#include <cstdint>
#include <cstring>
#include <unordered_map>
#include <utility>
#include <vector>

namespace {

using VideoVulkan::SetTable;
using VideoVulkan::WordHash;

struct Key {
    uint32_t stage = 0;
    uint32_t mask = 0;
    uint64_t cb[8] = {};
    uint64_t view[32] = {};
};

bool Same(const Key& a, const Key& b) {
    return std::memcmp(&a, &b, sizeof(Key)) == 0;
}

// The replaced lookup: draw.cpp's byte-wise hash, buckets of whole keys, all freed by a clear.
struct Reference {
    std::unordered_map<uint64_t, std::vector<std::pair<Key, uint64_t>>> sets;

    static uint64_t Hash(const Key& k) {
        uint64_t h = 1469598103934665603ull;
        unsigned char bytes[sizeof(Key)];
        std::memcpy(bytes, &k, sizeof(Key));
        for (const unsigned char b : bytes) {
            h ^= b;
            h *= 1099511628211ull;
        }
        return h;
    }
    uint64_t Lookup(const Key& k, uint64_t made) {
        auto& bucket = sets[Hash(k)];
        for (const auto& entry : bucket) {
            if (Same(entry.first, k)) return entry.second;
        }
        bucket.emplace_back(k, made);
        return made;
    }
};

uint32_t Next(uint32_t& seed) {
    seed = seed * 1664525u + 1013904223u;
    return seed >> 8;
}

// `hashBits`: how much of the word hash the table is given (0: every key collides).
template <class Gen>
bool Agrees(uint32_t seed, int frames, int draws, uint32_t variety, uint64_t hashBits) {
    SetTable<Key, uint64_t, Gen> table;
    uint64_t made = 0;
    for (int f = 0; f < frames; ++f) {
        table.Clear();
        Reference reference;
        int32_t last[2] = { -1, -1 };   // StageSet's memo
        for (int d = 0; d < draws; ++d) {
            Key k;
            k.stage = Next(seed) & 1;
            k.mask = Next(seed) % 4;
            k.cb[0] = 0x1000 + 0x40 * (Next(seed) % variety);
            k.view[Next(seed) % 2 * 31] = Next(seed) % variety;   // an image the hash leaves out
            const uint64_t fresh = ++made;
            const uint64_t want = reference.Lookup(k, fresh);

            uint64_t got = 0;
            const auto same = [&k](const Key& other) { return Same(other, k); };
            int32_t& memo = last[k.stage];
            if (memo >= 0 && same(table.KeyAt(memo))) {
                got = table.SetAt(memo);
            } else {
                WordHash h;
                h.Add(static_cast<uint64_t>(k.stage) << 32 | k.mask);
                h.AddWords(k.cb, sizeof(k.cb));
                const uint64_t hash = h.value & hashBits;
                memo = table.Find(hash, same);
                if (memo < 0) memo = table.Add(hash, k, fresh);
                got = table.SetAt(memo);
            }
            if (got != want) return false;
        }
        size_t entries = 0;
        for (const auto& bucket : reference.sets) entries += bucket.second.size();
        if (table.Size() != entries) return false;
    }
    return true;
}

}  // namespace

UNIT_TEST(vulkan_set_table_finds_the_set_the_buckets_found) {
    CHECK(Agrees<uint32_t>(1u, 40, 1500, 5, ~0ull));      // many repeats
    CHECK(Agrees<uint32_t>(2u, 10, 4000, 400, ~0ull));    // mostly new keys: the slots grow
    CHECK(Agrees<uint32_t>(3u, 10, 600, 12, 0ull));       // every key under one hash
    CHECK(Agrees<uint32_t>(4u, 10, 1500, 40, 0x380ull));  // eight hashes
}

// The generation wraps: a slot of an earlier frame never answers. 600 frames of an 8-bit generation.
UNIT_TEST(vulkan_set_table_generation_wrap) {
    CHECK(Agrees<uint8_t>(5u, 600, 60, 8, ~0ull));
    SetTable<int, int, uint8_t> table;
    const auto any = [](int) { return true; };
    table.Add(7, 1, 11);
    bool gone = true;
    for (int f = 0; f < 600; ++f) {
        table.Clear();
        gone = gone && table.Find(7, any) == -1;
    }
    CHECK(gone);
}

UNIT_TEST(vulkan_set_table_empty_and_freed) {
    SetTable<int, int> table;
    const auto any = [](int) { return true; };
    CHECK(table.Find(3, any) == -1);
    table.Clear();
    CHECK(table.Find(3, any) == -1);
    CHECK(table.Add(3, 30, 300) == 0);
    CHECK(table.Find(3, any) == 0);
    CHECK(table.Find(4, any) == -1);
    table.Free();
    CHECK(table.Size() == 0);
    CHECK(table.Find(3, any) == -1);
    CHECK(table.Add(3, 31, 301) == 0);
    CHECK(table.SetAt(table.Find(3, any)) == 301);
}
