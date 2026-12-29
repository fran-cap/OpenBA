// ============================================================================
// tests/unit/relocation_scan_test.cpp -- CACHE_ASSIGN: the residence re-balancer's search
// ============================================================================
// src/game/Component/relocation_scan.h against a transcription of retail's pair loop
// (PathGraph::ReassignWorkers 0x1400d62a0 phase 2 over Entity_ReassignCost_6c60 0x1400d6c60):
// the same choice, the same random draws in the same order, the same distance queries in the
// same order. docs/extensions/handins/CACHE_ASSIGN.md
// ============================================================================
#include "unit.h"
#include "Component/relocation_scan.h"

#include <cstdint>
#include <random>
#include <utility>
#include <vector>

namespace {

constexpr int kMap = 16;

// A town that writes down what it is asked.
struct Town {
    std::vector<uint8_t> reach;       // per (target, cell): the walk test
    std::vector<int32_t> distances;   // per (target, cell)
    std::vector<uint32_t> draws;
    std::vector<std::pair<uint32_t, uint32_t>> walks;
    std::vector<std::pair<uint32_t, uint32_t>> asked;

    void Draw(uint32_t nodes) { draws.push_back(nodes); }
    bool Reachable(uint32_t target, uint32_t cell) {
        walks.emplace_back(target, cell);
        return reach[target * kMap + cell] != 0;
    }
    int Distance(uint32_t target, uint32_t cell) {
        asked.emplace_back(target, cell);
        return distances[target * kMap + cell];
    }
    // EntityAnchorCell (0x140087fb0): the draw, then the cell.
    uint32_t AnchorCell(const RelocationScan::Worker& worker) {
        if (worker.nodes > 1) Draw(worker.nodes);
        return worker.cell;
    }
};

int32_t Retail(Town& town, const std::vector<RelocationScan::Worker>& workers,
               const std::vector<uint32_t>& targets, int32_t threshold) {
    int32_t best = -1;
    for (size_t t = 0; t < targets.size(); ++t) {
        uint32_t total = 0;
        for (const RelocationScan::Worker& worker : workers) {
            const uint32_t cell = town.AnchorCell(worker);
            if (town.Reachable(targets[t], cell)) {
                total += static_cast<uint32_t>(town.Distance(targets[t], cell));
            }
        }
        const int32_t cost = static_cast<int32_t>(total);
        if (cost < threshold) {
            threshold = cost;
            best = static_cast<int32_t>(t);
        }
    }
    return best;
}

int32_t Fast(Town& town, const std::vector<RelocationScan::Worker>& workplaces,
             const std::vector<uint32_t>& targets, int32_t threshold) {
    // As CollectWorkers (citizen_reassign_workers.cpp): the cells, with the first draws.
    std::vector<RelocationScan::Worker> workers;
    for (const RelocationScan::Worker& worker : workplaces) {
        workers.push_back({ town.AnchorCell(worker), worker.nodes });
    }
    return RelocationScan::Nearest(
        workers.data(), workers.size(), targets.data(), targets.size(), threshold,
        [&](uint32_t nodes) { town.Draw(nodes); },
        [&](uint32_t target, uint32_t cell) { return town.Reachable(target, cell); },
        [&](uint32_t target, uint32_t cell) { return town.Distance(target, cell); });
}

}  // namespace

UNIT_TEST(relocation_scan_equals_retail_on_random_towns) {
    std::mt19937 rng(62);
    int moved = 0;
    size_t draws = 0;
    for (int round = 0; round < 20000; ++round) {
        Town town;
        const int32_t spread = 1 + static_cast<int32_t>(rng() % 40);
        for (int i = 0; i < kMap * kMap; ++i) {
            town.reach.push_back(rng() % 5 != 0);
            town.distances.push_back(static_cast<int32_t>(rng() % spread));
        }
        std::vector<RelocationScan::Worker> workers(rng() % 6);
        for (RelocationScan::Worker& worker : workers) {
            worker.cell = static_cast<uint32_t>(rng() % kMap);
            worker.nodes = static_cast<uint32_t>(rng() % 5);
        }
        // At least one destination, as in the game: the search runs only while one is left.
        std::vector<uint32_t> targets(1 + rng() % 12);
        for (uint32_t& target : targets) target = static_cast<uint32_t>(rng() % kMap);
        const int32_t threshold = static_cast<int32_t>(rng() % 60);

        Town retail = town;
        const int32_t want = Retail(retail, workers, targets, threshold);
        const int32_t got = Fast(town, workers, targets, threshold);
        CHECK(got == want);
        CHECK(town.draws == retail.draws);
        CHECK(town.walks == retail.walks);
        CHECK(town.asked == retail.asked);
        moved += want >= 0;
        draws += retail.draws.size();
    }
    CHECK(moved > 1000);
    CHECK(draws > 10000);
}

UNIT_TEST(relocation_scan_takes_the_first_of_equal_destinations) {
    Town town;
    town.reach.assign(kMap * kMap, 1);
    town.distances.assign(kMap * kMap, 7);
    const std::vector<RelocationScan::Worker> workers = { { 3, 0 } };
    const std::vector<uint32_t> targets = { 5, 6, 7 };
    CHECK(Fast(town, workers, targets, 8) == 0);
    CHECK(Fast(town, workers, targets, 7) == -1);   // strictly less than its own cost
}
