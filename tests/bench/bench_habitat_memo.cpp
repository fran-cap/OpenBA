// tests/bench/bench_habitat_memo.cpp -- CACHE_COMPS C22: one PopulationComponent update, scan against memo
#include "../unit/habitat_memo_test.cpp"

#include "bench.h"

// One update visits a sixteenth of the habitat cells. Ten map cells are written before each call, as in the
// test; both sides read the same map.
BENCH(habitat_memo) {
    if (shape.shuffled) {
        return;   // a dense grid: no object order
    }
    CellStamp::Invalidate();
    World world(shape.mapSize);
    const size_t cellCount = static_cast<size_t>(shape.mapSize) * static_cast<size_t>(shape.mapSize);
    std::mt19937 rng(22);
    for (size_t i = 0; i < cellCount; ++i) {
        world.cells[i].terrainType = static_cast<PathType>(rng() % 11);
    }
    Numbers numbers;
    HabitatMemo::Table table;
    const int dim = shape.mapSize / numbers.block;
    const int count = dim * dim;
    HabitatMemo::Key key;
    key.cells           = world.cells.get();
    key.mapSize         = shape.mapSize;
    key.habitatDim      = dim;
    key.habitatCells    = count;
    key.block           = numbers.block;
    key.habitatTerrain  = numbers.habitatTerrain;
    key.blockingTerrain = numbers.blockingTerrain;
    key.habitatDensity  = numbers.habitatDensity;
    key.blockedByEntity = numbers.blockedByEntity;

    int cursor[2] = { 0, count / 2 };
    bench::Compare(
        "habitat_memo: one update", shape,
        [&](int side) {
            if (side == 0) {
                return;   // the old side keeps nothing: a write does not concern it
            }
            for (int i = 0; i < 10; ++i) {
                MapCell& cell = world.cells[rng() % cellCount];
                cell.blocker = nullptr;   // written with what it holds: the answers stay the same
                CellStamp::NoteWrite(&cell);
            }
        },
        [&] {
            uint64_t sum = 0;
            for (int i = 0; i < count / 16; ++i) {
                sum = bench::Mix(sum, static_cast<uint64_t>(RetailScan(world, numbers, dim, cursor[0])));
                cursor[0] = (cursor[0] + 1) % count;
            }
            return bench::Keep(sum);
        },
        [&] {
            uint64_t sum = 0;
            HabitatMemo::Entry* const memo = table.Use(key);
            for (int i = 0; i < count / 16; ++i) {
                const int idx = cursor[1];
                const uint64_t stamp = CellStamp::RectStamp(world.cells.get(), shape.mapSize, (idx % dim) * numbers.block,
                                                            (idx / dim) * numbers.block, numbers.block, numbers.block);
                if (!HabitatMemo::Stands(memo[idx], stamp)) {
                    memo[idx].density = RetailScan(world, numbers, dim, idx);
                    memo[idx].clock = CellStamp::Now();
                }
                sum = bench::Mix(sum, static_cast<uint64_t>(memo[idx].density));
                cursor[1] = (cursor[1] + 1) % count;
            }
            return bench::Keep(sum);
        });
    CellStamp::Invalidate();
}
