// ============================================================================
// tests/unit/road_cells_test.cpp -- CACHE_ROAD: the road cells of the mesh rebuild
// ============================================================================
// src/game/Action/road_cells.{h,cpp} against a transcription of the cell scan of retail's
// WorldGeometry::RebuildRoadMesh (0x1400af370) over 48-byte cells: the cells visited, their
// order, their road type and their 3x3 mask, which with the heights decide the whole mesh.
// docs/extensions/handins/CACHE_ROAD.md
// ============================================================================
#include "unit.h"
#include "Action/road_cells.h"

#include <array>
#include <cstdint>
#include <random>
#include <vector>

namespace {

struct Cell48 {
    uint8_t before[0x2A];
    uint8_t roadType;
    uint8_t roadAlpha;
    uint8_t after[4];
};
static_assert(sizeof(Cell48) == 0x30);

struct Visit {
    int     blockX;
    int     blockY;
    int     col;
    int     row;
    uint8_t type;
    std::array<uint8_t, 9> mask;
    bool operator==(const Visit& o) const {
        return blockX == o.blockX && blockY == o.blockY && col == o.col && row == o.row && type == o.type &&
               mask == o.mask;
    }
};

// 0x1400af370's loops: blocks row by row, the cells of a block row by row. `typeAt` reads the
// type of a cell, `skip` drops a whole block (retail drops none).
template <class TypeAt, class Skip>
std::vector<Visit> Scan(int size, int block, TypeAt typeAt, Skip skip) {
    std::vector<Visit> out;
    for (int by = 0; by < size; by += block) {
        for (int bx = 0; bx < size; bx += block) {
            if (skip(bx, by)) continue;
            for (int dy = 0; dy < block; ++dy) {
                for (int dx = 0; dx < block; ++dx) {
                    const int col = bx + dx;
                    const int row = by + dy;
                    const uint8_t type = typeAt(row * size + col);
                    if (type == 0xFF) continue;
                    Visit v{ bx, by, col, row, type, {} };
                    for (int slot = 0; slot < 9; ++slot) {
                        const int x = col + slot % 3 - 1;
                        const int y = row + slot / 3 - 1;
                        if (slot == 4) {
                            v.mask[slot] = 1;
                        } else if (x < 0 || x >= size || y < 0 || y >= size) {
                            v.mask[slot] = 0;
                        } else {
                            v.mask[slot] = typeAt(y * size + x) != 0xFF;
                        }
                    }
                    out.push_back(v);
                }
            }
        }
    }
    return out;
}

std::vector<Visit> Retail(const std::vector<Cell48>& cells, int size, int block) {
    return Scan(size, block, [&](int i) { return cells[static_cast<size_t>(i)].roadType; },
                [](int, int) { return false; });
}

std::vector<Visit> Dense(const RoadCells::Index& roads) {
    return Scan(roads.size, roads.block, [&](int i) { return roads.type[static_cast<size_t>(i)]; },
                [&](int x, int y) { return roads.BlockEmpty(x, y); });
}

std::vector<Cell48> NoRoads(int size) {
    Cell48 empty = {};
    empty.roadType = 0xFF;
    return std::vector<Cell48>(static_cast<size_t>(size) * static_cast<size_t>(size), empty);
}

}  // namespace

UNIT_TEST(road_cells_scan_equals_retail_under_random_edits) {
    std::mt19937 rng(1400);
    const int blocks[] = { 1, 2, 3, 4, 8, 32 };
    size_t most = 0;
    for (int map = 0; map < 300; ++map) {
        const int block = blocks[rng() % 6];
        const int size  = block * (1 + static_cast<int>(rng() % 5));
        CHECK(RoadCells::Index::Fits(size, block));
        std::vector<Cell48> cells = NoRoads(size);
        RoadCells::Index roads;
        roads.Reset(size, block);
        for (int step = 0; step < 20; ++step) {
            const int edits = 1 + static_cast<int>(rng() % 40);
            const unsigned remove = rng() % 101;   // percent of the edits that take a road away
            for (int e = 0; e < edits; ++e) {
                const int cell = static_cast<int>(rng() % cells.size());
                // Types 0..2: a new road, the same again, an upgrade, a downgrade, no road twice.
                const uint8_t type = rng() % 100 < remove ? 0xFF : static_cast<uint8_t>(rng() % 3);
                cells[static_cast<size_t>(cell)].roadType = type;
                roads.Set(cell, type);
            }
            const std::vector<Visit> want = Retail(cells, size, block);
            CHECK(Dense(roads) == want);
            most = want.size() > most ? want.size() : most;
        }
    }
    CHECK(most > 100);   // the maps did carry roads
}

UNIT_TEST(road_cells_scan_equals_retail_on_every_4x4_map) {
    // Every road pattern of a 4x4 map in 2x2 blocks, each reached from the one before by its
    // changed cells alone.
    std::vector<Cell48> cells = NoRoads(4);
    RoadCells::Index roads;
    roads.Reset(4, 2);
    for (int bits = 0; bits < 65536; ++bits) {
        for (int i = 0; i < 16; ++i) {
            const uint8_t type = ((bits >> i) & 1) != 0 ? 1 : 0xFF;
            if (cells[static_cast<size_t>(i)].roadType == type) continue;
            cells[static_cast<size_t>(i)].roadType = type;
            roads.Set(i, type);
        }
        if (Dense(roads) != Retail(cells, 4, 2)) {
            CHECK(!"a 4x4 map differs");
            return;
        }
    }
}

UNIT_TEST(road_cells_block_counts_hold_a_full_map) {
    RoadCells::Index roads;
    roads.Reset(64, 32);
    for (int i = 0; i < 64 * 64; ++i) roads.Set(i, 0);
    for (uint16_t count : roads.count) CHECK_EQ(count, 32 * 32);
    for (int i = 0; i < 64 * 64; ++i) roads.Set(i, 0xFF);
    for (uint16_t count : roads.count) CHECK_EQ(count, 0);
    roads.Set(5, 1);
    roads.Reset(64, 32);
    CHECK(roads.BlockEmpty(0, 0));
    CHECK_EQ(roads.type[5], 0xFF);
}

UNIT_TEST(road_cells_refuse_a_map_of_partial_blocks) {
    CHECK(RoadCells::Index::Fits(256, 32));
    CHECK(RoadCells::Index::Fits(384, 32));
    CHECK(RoadCells::Index::Fits(512, 32));
    CHECK(!RoadCells::Index::Fits(500, 32));
    CHECK(!RoadCells::Index::Fits(0, 32));
    CHECK(!RoadCells::Index::Fits(512, 0));
    CHECK(!RoadCells::Index::Fits(512, 256));   // a full block would not fit its counter
}
