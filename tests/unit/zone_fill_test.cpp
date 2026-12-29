// ============================================================================
// tests/unit/zone_fill_test.cpp -- ZONEFILL: the zone flood on dense arrays
// ============================================================================
// src/game/Action/zone_fill.{h,cpp} against a plain transcription of retail's fill
// (Map::FillZones 0x14009c480, Map::FillZone 0x14009c170: first in, first out, one queue
// entry per cell, its strict diagonal bounds). docs/extensions/handins/ZONEFILL.md
// ============================================================================
#include "unit.h"
#include "Action/zone_fill.h"

#include <deque>
#include <random>
#include <vector>

namespace {

void RetailFillZone(const std::vector<uint8_t>& walk, int size, int seed, uint16_t zone,
                    std::vector<uint16_t>& zones) {
    std::deque<int> queue{ seed };
    while (!queue.empty()) {
        const int cell = queue.front();
        queue.pop_front();
        const int y        = cell / size;
        const int rowStart = size * y;
        const int rowEnd   = (y + 1) * size - 1;
        if (zones[cell] != 0 || !walk[cell]) continue;
        int left = cell, right = cell;
        for (int i = cell - 1; i >= rowStart && walk[i]; --i) left = i;
        for (int i = cell + 1; i <= rowEnd && walk[i]; ++i) right = i;
        for (int i = left; i <= right; ++i) zones[i] = zone;
        if (rowStart < left - 1) --left;
        if (right + 1 < rowEnd) ++right;
        if (y > 0)
            for (int i = left; i <= right; ++i)
                if (zones[i - size] == 0 && walk[i - size]) queue.push_back(i - size);
        if (y < size - 1)
            for (int i = left; i <= right; ++i)
                if (zones[i + size] == 0 && walk[i + size]) queue.push_back(i + size);
    }
}

std::vector<uint16_t> Retail(const std::vector<uint8_t>& walk, int size) {
    std::vector<uint16_t> zones(walk.size(), 0);
    uint16_t next = 1;
    for (int i = 0; i < size * size; ++i)
        if (walk[i] && zones[i] == 0) RetailFillZone(walk, size, i, next++, zones);
    return zones;
}

std::vector<uint16_t> Dense(const std::vector<uint8_t>& walk, int size) {
    std::vector<uint16_t> zones(walk.size(), 0xdead);   // Label clears what the last fill left
    std::vector<int32_t> work{ 1, 2, 3 };
    ZoneFill::Label(walk.data(), size, zones.data(), work);
    return zones;
}

}  // namespace

UNIT_TEST(zone_fill_equals_retail_on_random_maps) {
    std::mt19937 rng(20090);
    int most = 0;
    for (int map = 0; map < 3000; ++map) {
        const int size = 1 + static_cast<int>(rng() % 24);
        const unsigned open = rng() % 101;   // percent walkable: empty to full
        std::vector<uint8_t> walk(static_cast<size_t>(size) * size);
        for (uint8_t& w : walk) w = rng() % 100 < open;
        const std::vector<uint16_t> want = Retail(walk, size);
        CHECK(Dense(walk, size) == want);
        for (uint16_t z : want) most = z > most ? z : most;
    }
    CHECK(most > 20);   // the maps did hold many zones
}

UNIT_TEST(zone_fill_equals_retail_on_every_4x4_map) {
    // Every connection rule at once, the edge columns included.
    for (int bits = 0; bits < 65536; ++bits) {
        std::vector<uint8_t> walk(16);
        for (int i = 0; i < 16; ++i) walk[i] = (bits >> i) & 1;
        if (Dense(walk, 4) != Retail(walk, 4)) {
            CHECK(!"a 4x4 map differs");
            return;
        }
    }
}

UNIT_TEST(zone_fill_keeps_the_strict_edge_columns) {
    // Diagonal neighbours join in the middle of the map, but not into column 0.
    const std::vector<uint8_t> middle = { 0, 0, 0, 0, 0,
                                          0, 1, 0, 0, 0,
                                          0, 0, 1, 0, 0,
                                          0, 0, 0, 0, 0,
                                          0, 0, 0, 0, 0 };
    const std::vector<uint16_t> joined = Dense(middle, 5);
    CHECK(joined[6] == 1 && joined[12] == 1);
    const std::vector<uint8_t> edge = { 0, 1, 0, 0, 0,
                                        1, 0, 0, 0, 0,
                                        0, 0, 0, 0, 0,
                                        0, 0, 0, 0, 0,
                                        0, 0, 0, 0, 0 };
    const std::vector<uint16_t> apart = Dense(edge, 5);
    CHECK(apart[1] == 1 && apart[5] == 2);
}
