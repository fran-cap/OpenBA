// ============================================================================
// tests/unit/habitat_memo_test.cpp -- the memo of PopulationComponent's habitat scans
// ============================================================================
// src/game/Component/habitat_memo.h over the real CellStamp clock, driven as
// PopulationComponent::Update drives it (0x140054070), against a transcription of
// ScanHabitability (0x140053b50) run on every visit. Cells are written at random between
// the visits, each write followed by CellStamp::NoteWrite; the grid is also rewritten
// whole (Invalidate) and the description's numbers change.
// docs/extensions/handins/CACHE_COMPS.md
// ============================================================================
#include "unit.h"
#include "Component/habitat_memo.h"
#include "Entity/ComponentEntity.h"   // complete, for MapCell::blocker's InternalPtr
#include "Game/Map.h"
#include "Game/cell_stamp.h"

#include <memory>
#include <random>

namespace {

struct Numbers {
    int      block = 8;
    uint32_t habitatTerrain = 0xe1f;
    uint32_t blockingTerrain = 0;
    bool     blockedByEntity = true;
    int      habitatDensity = 4;
};

struct World {
    int size;
    std::unique_ptr<MapCell[]> cells;

    explicit World(int s) : size(s), cells(new MapCell[static_cast<size_t>(s) * s]()) {}
};

ComponentEntity* Tag(uintptr_t n) {
    return reinterpret_cast<ComponentEntity*>(n * 16);   // CAST-OK: a tag, only tested for null
}

int RetailScan(const World& world, const Numbers& scan, int gridDim, int cellIndex) {
    int walkable = 0;
    unsigned orFlags = 0;
    const int rowStart = (cellIndex / gridDim) * scan.block;
    const int colStart = (cellIndex % gridDim) * scan.block;
    for (int r = rowStart; r < rowStart + scan.block; ++r) {
        for (int c = colStart; c < colStart + scan.block; ++c) {
            const MapCell& tile = world.cells[static_cast<size_t>(world.size) * r + c];
            const unsigned bit = 1u << (static_cast<uint8_t>(tile.terrainType) & 0x1f);
            if ((bit & scan.habitatTerrain) != 0) ++walkable;
            orFlags |= scan.blockingTerrain & bit;
            if (scan.blockedByEntity && !tile.blocker.IsNull()) orFlags |= 1;
        }
    }
    return (orFlags == 0 && walkable > 0) ? scan.habitatDensity : 0;
}

struct Tally {
    int differences = 0;
    int hits = 0;
    int scans = 0;
};

// Runs `visits` round-robin visits. `noteWrites` false leaves the clock behind on purpose.
Tally Drive(uint32_t seed, int size, int block, int visits, bool noteWrites) {
    std::mt19937 rng(seed);
    CellStamp::Invalidate();
    World world(size);
    Numbers numbers;
    numbers.block = block;
    numbers.blockingTerrain = 1u << 7;
    HabitatMemo::Table table;
    const int dim = size / block;
    const int count = dim * dim;
    Tally tally;
    for (int visit = 0; visit < visits; ++visit) {
        if (rng() % count < 10) {   // about ten writes between two visits of a cell
            MapCell& cell = world.cells[rng() % (static_cast<size_t>(size) * size)];
            if (rng() % 2 == 0) {
                cell.terrainType = static_cast<PathType>(rng() % 11);
            } else {
                cell.blocker = rng() % 2 == 0 ? Tag(1 + rng() % 5) : nullptr;
            }
            if (noteWrites) CellStamp::NoteWrite(&cell);
        }
        if (visit % 24001 == 24000) {   // a bulk rewrite
            for (int i = 0; i < size * size; ++i) {
                world.cells[i].terrainType = static_cast<PathType>(rng() % 16 == 0 ? 7 : 2);
                world.cells[i].blocker = nullptr;
            }
            CellStamp::Invalidate();
        }
        if (visit % 20011 == 20010) numbers.habitatDensity = 1 + static_cast<int>(rng() % 6);
        if (visit % 31013 == 31012) numbers.blockedByEntity = !numbers.blockedByEntity;

        HabitatMemo::Key key;
        key.cells           = world.cells.get();
        key.mapSize         = size;
        key.habitatDim      = dim;
        key.habitatCells    = count;
        key.block           = numbers.block;
        key.habitatTerrain  = numbers.habitatTerrain;
        key.blockingTerrain = numbers.blockingTerrain;
        key.habitatDensity  = numbers.habitatDensity;
        key.blockedByEntity = numbers.blockedByEntity;
        HabitatMemo::Entry* memo = table.Use(key);

        const int idx = visit % count;
        const uint64_t stamp = CellStamp::RectStamp(world.cells.get(), size, (idx % dim) * block,
                                                    (idx / dim) * block, block, block);
        int density;
        if (HabitatMemo::Stands(memo[idx], stamp)) {
            density = memo[idx].density;
            ++tally.hits;
        } else {
            density = RetailScan(world, numbers, dim, idx);
            memo[idx].clock = CellStamp::Now();
            memo[idx].density = density;
            ++tally.scans;
        }
        tally.differences += density != RetailScan(world, numbers, dim, idx);
    }
    CellStamp::Invalidate();
    return tally;
}

}  // namespace

UNIT_TEST(habitat_memo_equals_a_scan_on_every_visit) {
    const int blocks[] = { 1, 3, 8, 16, 20 };   // inside one stamp block, across several, unaligned
    for (int block : blocks) {
        const Tally tally = Drive(100 + block, 96, block, 120000, true);
        CHECK_EQ(tally.differences, 0);
        CHECK(tally.hits > 100);
        CHECK(tally.scans > 100);
    }
}

UNIT_TEST(habitat_memo_test_sees_a_missing_note) {
    CHECK(Drive(7, 96, 8, 30000, false).differences > 0);
}

UNIT_TEST(habitat_memo_a_block_outside_the_grid_is_always_scanned) {
    const HabitatMemo::Entry entry{ 1000, 4 };
    CHECK(!HabitatMemo::Stands(entry, CellStamp::kUncacheable));
    CHECK(!HabitatMemo::Stands(HabitatMemo::Entry{}, 0));
    CHECK(HabitatMemo::Stands(entry, 1000));
    CHECK(!HabitatMemo::Stands(entry, 1001));
}
