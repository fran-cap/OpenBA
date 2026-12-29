// tests/bench/bench_assign_candidates.cpp -- CACHE_ASSIGN: the employment picks, a tree per need against heaps
#include "../unit/assign_candidates_test.cpp"

#include "bench.h"

BENCH(assign_candidates) {
    if (shape.shuffled) {
        return;   // the input is three dense arrays: no object order
    }
    std::mt19937 rng(43);
    Town town;
    town.needCount = 54;
    for (int home = 0; home < shape.buildings; ++home) {
        for (int n = 0; n < town.needCount; ++n) {
            town.costs.push_back(static_cast<int32_t>(rng() % 300));
        }
    }
    // Rows are numbered as their first citizens come, and none is without one, as the pass makes them.
    std::vector<int32_t> rowOfHome(static_cast<size_t>(shape.buildings), -1);
    int32_t rows = 0;
    for (int c = 0; c < shape.citizens; ++c) {
        int32_t& row = rowOfHome[rng() % rowOfHome.size()];
        if (row < 0) {
            row = rows++;
        }
        town.rowOfRank.push_back(row);
    }
    for (int n = 0; n < town.needCount; ++n) {
        town.seats.push_back(1 + static_cast<int>(rng() % 8) * shape.scale);
    }
    AssignCandidates::Table table;
    const auto hash = [](const Outcome& outcome) {
        uint64_t h = outcome.left.size();
        for (const auto& pick : outcome.picks) {
            h = bench::Mix(h, static_cast<uint64_t>(pick.first) * 65536 + static_cast<uint64_t>(pick.second));
        }
        return h;
    };
    bench::Compare(
        "assign_candidates: the picks", shape, [&] { return hash(Retail(town)); },
        [&] { return hash(Fast(town, table)); });
}
