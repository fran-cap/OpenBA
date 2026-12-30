// tests/bench/bench_home_rows.cpp -- CACHE_ASSIGN: the commute costs, one ask per citizen and need against rows
#include "../unit/home_rows_test.cpp"

#include "bench.h"

// Every pair is stored, as ProcessPaths leaves them. The test's World keeps the pairs in a std::map where the
// game has a hash, so an ask costs more here than in the game, on both sides.
BENCH(home_rows) {
    constexpr int kTownCells = 4096;
    constexpr int kRegions = 60;
    std::mt19937 rng(30);
    World world;
    for (int c = 0; c < kTownCells; ++c) {
        world.region.push_back(static_cast<int32_t>(rng() % kRegions));
        world.zone.push_back(0);
    }
    for (int high = 0; high < kRegions; ++high) {
        for (int low = 0; low <= high; ++low) {
            world.stored[{ high, low }] = static_cast<int32_t>(rng() % 60);
        }
    }
    bench::Arena<int32_t> homes(shape.buildings, 0x200, shape.shuffled, 8);
    for (int i = 0; i < homes.Size(); ++i) {
        *homes.At(i) = static_cast<int32_t>(rng() % kTownCells);
    }
    std::vector<int32_t> needCells(static_cast<size_t>(54 * shape.scale));
    for (int32_t& cell : needCells) {
        cell = static_cast<int32_t>(rng() % kTownCells);
    }
    const size_t needs = needCells.size();
    std::vector<const int32_t*> homeOf;
    for (int c = 0; c < shape.citizens; ++c) {
        homeOf.push_back(homes.At(static_cast<int>(rng() % static_cast<uint32_t>(homes.Size()))));
    }
    AssignCandidates::HomeRows rows;
    std::vector<int32_t> costs;
    bench::Compare(
        "home_rows: AssignCitizens' costs", shape,
        [&] {
            uint64_t hash = 0;
            for (const int32_t* home : homeOf) {
                int64_t sum = 0;
                for (const int32_t cell : needCells) {
                    sum += world.RegionPairCost(*home, cell);
                }
                hash = bench::Mix(hash, static_cast<uint64_t>(sum));
            }
            return hash;
        },
        [&] {
            rows.Clear();
            costs.clear();
            Source source{ world, needCells, {}, -1 };
            uint64_t hash = 0;
            for (const int32_t* home : homeOf) {
                int32_t row = rows.Find(home, world.changes);
                if (row < 0) {
                    const size_t at = costs.size();
                    costs.resize(at + needs);
                    row = static_cast<int32_t>(at / needs);
                    if (AssignCandidates::FillRow(source, *home, needs, costs.data() + at)) {
                        rows.Keep(home, row);
                    }
                }
                int64_t sum = 0;   // the check only: the game reads the row once, in the heaps
                for (size_t n = 0; n < needs; ++n) {
                    sum += costs[static_cast<size_t>(row) * needs + n];
                }
                hash = bench::Mix(hash, static_cast<uint64_t>(sum));
            }
            return hash;
        });
}
