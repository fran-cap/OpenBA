// tests/bench/bench_zone_fill.cpp -- ZONEFILL: the walk zones of a whole map
#include "../unit/zone_fill_test.cpp"

#include "bench.h"

BENCH(zone_fill) {
    if (shape.shuffled) {
        return;   // a dense grid: no object order
    }
    const int size = shape.mapSize;
    std::mt19937 rng(20);
    std::vector<uint8_t> walk(static_cast<size_t>(size) * static_cast<size_t>(size), 1);
    for (int block = 0; block < 400 * shape.scale; ++block) {   // buildings and ponds
        const int x = static_cast<int>(rng() % static_cast<uint32_t>(size - 8));
        const int y = static_cast<int>(rng() % static_cast<uint32_t>(size - 8));
        for (int i = 0; i < 64; ++i) {
            walk[static_cast<size_t>((y + i / 8) * size + x + i % 8)] = 0;
        }
    }
    for (int i = 0; i < size; ++i) {   // a river
        walk[static_cast<size_t>(i * size + size / 2)] = 0;
        walk[static_cast<size_t>(i * size + size / 2 + 1)] = 0;
    }
    const auto hash = [](const std::vector<uint16_t>& zones) {
        uint64_t h = 0;
        for (size_t i = 0; i < zones.size(); i += 97) {
            h = bench::Mix(h, zones[i]);
        }
        return h;
    };
    // The retail side reads one byte per cell as the test's does; the game's reads 48-byte map cells.
    bench::Compare(
        "zone_fill: the whole map", shape, [&] { return hash(Retail(walk, size)); },
        [&] { return hash(Dense(walk, size)); });
}
