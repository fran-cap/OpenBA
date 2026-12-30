// tests/bench/bench_region_pair.cpp -- CACHE_ROAD 3: a stored pair's distance, hash and ring against the hash cell
#include "../unit/region_pair_index_test.cpp"

#include "bench.h"

BENCH(region_pair) {
    if (shape.shuffled) {
        return;   // a hash and a ring: no object order
    }
    struct Entry {   // RegionPairEntry's 24 bytes
        int32_t distance;
        int32_t other[5];
    };
    int owner = 0;
    RegionPairIndex::Reset(reinterpret_cast<const RegionPairCache*>(&owner));   // CAST-OK: an opaque owner token
    const int pairs = 30000 * shape.scale;   // x4: near the ring's 131,072
    const int regions = 2000;
    std::vector<Entry> ring(0x20000);
    std::vector<std::pair<int, int>> keys;
    std::map<std::pair<int, int>, int> seen;
    Rng rng(0x9A1B0003);
    while (static_cast<int>(keys.size()) < pairs) {
        const int a = rng.Below(regions);
        const int b = rng.Below(regions);
        const std::pair<int, int> key(a < b ? b : a, a < b ? a : b);
        if (!seen.emplace(key, 0).second) {
            continue;
        }
        const int slot = static_cast<int>(keys.size());
        ring[static_cast<size_t>(slot)].distance = rng.Below(6000);
        RegionPairIndex::Insert(key.first, key.second, slot, ring[static_cast<size_t>(slot)].distance);
        keys.push_back(key);
    }
    std::vector<std::pair<int, int>> asked;
    for (int i = 0; i < 100000; ++i) {
        asked.push_back(keys[static_cast<size_t>(rng.Below(pairs))]);
    }
    constexpr size_t kCall = 1000;
    size_t at[2] = { 0, asked.size() / 2 };
    bench::Compare(
        "region_pair: 1,000 distances", shape,
        [&] {
            uint64_t sum = 0;
            for (size_t i = at[0]; i < at[0] + kCall; ++i) {
                const int slot = RegionPairIndex::Find(asked[i].first, asked[i].second);
                sum += static_cast<uint64_t>(ring[static_cast<size_t>(slot)].distance);
            }
            at[0] = (at[0] + kCall) % asked.size();
            return bench::Keep(sum);
        },
        [&] {
            uint64_t sum = 0;
            for (size_t i = at[1]; i < at[1] + kCall; ++i) {
                sum += static_cast<uint64_t>(RegionPairIndex::Distance(asked[i].first, asked[i].second));
            }
            at[1] = (at[1] + kCall) % asked.size();
            return bench::Keep(sum);
        });
}
