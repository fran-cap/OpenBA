// ============================================================================
// tests/unit/home_rows_test.cpp -- CACHE_ASSIGN: when a home's row of commute costs is shared
// ============================================================================
// src/game/Component/home_rows.h against retail's asks (PathGraph::AssignCitizens 0x1400d43b0
// phase 3 over PathGraph::RegionPairCost 0x1400d6060): one ask per citizen x need, each reading the
// two cells' region ids. The model has what makes a repeated ask answer differently: a missed pair
// answers 0 and stores its cost, and its search first rebuilds dirty regions, which renumbers them
// (RegionGraph::Flush 0x1400a8a90 from PathLength 0x1400a8ba0).
// docs/extensions/handins/CACHE_ASSIGN.md
// ============================================================================
#include "unit.h"
#include "Component/home_rows.h"

#include <algorithm>
#include <cstdint>
#include <map>
#include <random>
#include <utility>
#include <vector>

namespace {

constexpr int kCells = 24;
constexpr int32_t kUnreachable = 0x1000000;

struct World {
    std::vector<int32_t> region;     // per cell, -1 = none
    std::vector<int32_t> rebuilt;    // the ids after the next rebuild
    std::vector<uint8_t> zone;       // per cell
    bool dirty = false;
    long long changes = 0;
    std::map<std::pair<int32_t, int32_t>, int32_t> stored;
    std::vector<std::pair<int32_t, int32_t>> searched;   // the CalcDistance calls, in order

    int32_t Between(int32_t from, int32_t to, int32_t regionA, int32_t regionB, bool& missed) {
        if (regionA < 0 || regionB < 0) return std::abs(from - to);
        const std::pair<int32_t, int32_t> key(std::max(regionA, regionB), std::min(regionA, regionB));
        const auto it = stored.find(key);
        if (it != stored.end()) return it->second < 0 ? kUnreachable : it->second;
        missed = true;
        searched.emplace_back(from, to);
        if (dirty) {
            dirty = false;
            region = rebuilt;
            ++changes;
        }
        stored[key] = 2 + (from * 31 + to * 17) % 40;
        return 0;
    }

    int32_t RegionPairCost(int32_t from, int32_t to) {
        if (zone[from] != zone[to]) return kUnreachable;
        bool missed = false;
        return Between(from, to, region[from], region[to], missed);
    }
};

// CostRowSource's shape (citizen_assign_citizens.cpp).
struct Source {
    World& world;
    const std::vector<int32_t>& needCells;
    std::vector<int32_t> region;
    long long regionChanges = -1;

    void Refresh() {
        if (region.size() == needCells.size() && regionChanges == world.changes) return;
        region.clear();
        for (int32_t cell : needCells) region.push_back(world.region[cell]);
        regionChanges = world.changes;
    }
    int32_t Cost(int32_t from, size_t need, bool& missed) {
        const int32_t to = needCells[need];
        if (world.zone[from] != world.zone[to]) return kUnreachable;
        return world.Between(from, to, world.region[from], region[need], missed);
    }
};

}  // namespace

UNIT_TEST(home_rows_equal_one_ask_per_citizen_and_need) {
    std::mt19937 rng(30);
    AssignCandidates::HomeRows rows;   // one call's leftovers meet the next, as in the game
    int shared = 0;
    int rebuildsInside = 0;
    for (int round = 0; round < 20000; ++round) {
        World retail;
        const int regions = 1 + static_cast<int>(rng() % 8);
        for (int c = 0; c < kCells; ++c) {
            retail.region.push_back(static_cast<int32_t>(rng() % (regions + 1)) - 1);
            retail.rebuilt.push_back(static_cast<int32_t>(rng() % (regions + 1)) - 1);
            retail.zone.push_back(static_cast<uint8_t>(rng() % 8 == 0));
        }
        // Most pairs are stored before the pass, as ProcessPaths leaves them.
        const uint32_t absent = rng() % 6;
        for (int high = 0; high < regions; ++high) {
            for (int low = 0; low <= high; ++low) {
                if (rng() % 10 < absent) continue;
                retail.stored[{ high, low }] = static_cast<int32_t>(rng() % 30) - 1;
            }
        }
        retail.dirty = rng() % 2 == 0;
        World fast = retail;

        std::vector<int32_t> homes(1 + rng() % 6);
        for (int32_t& cell : homes) cell = static_cast<int32_t>(rng() % kCells);
        std::vector<int32_t> needCells(rng() % 8);
        for (int32_t& cell : needCells) cell = static_cast<int32_t>(rng() % kCells);

        rows.Clear();
        Source source{ fast, needCells, {}, -1 };
        std::vector<int32_t> costs;
        const int citizens = 1 + static_cast<int>(rng() % 20);
        for (int c = 0; c < citizens; ++c) {
            const int32_t* home = &homes[rng() % homes.size()];
            std::vector<int32_t> want;
            for (int32_t cell : needCells) want.push_back(retail.RegionPairCost(*home, cell));

            int32_t row = rows.Find(home, fast.changes);
            if (row >= 0) {
                ++shared;
            } else {
                const size_t at = costs.size();
                costs.resize(at + needCells.size());
                row = static_cast<int32_t>(needCells.empty() ? 0 : at / needCells.size());
                if (AssignCandidates::FillRow(source, *home, needCells.size(), costs.data() + at)) {
                    rows.Keep(home, row);
                }
            }
            const auto first = costs.begin() + row * static_cast<int64_t>(needCells.size());
            CHECK(std::equal(want.begin(), want.end(), first));
        }
        CHECK(fast.stored == retail.stored);
        CHECK(fast.searched == retail.searched);
        CHECK(fast.region == retail.region);
        rebuildsInside += static_cast<int>(retail.changes);
    }
    CHECK(shared > 10000);
    CHECK(rebuildsInside > 1000);
}

UNIT_TEST(home_rows_forget_every_row_at_a_rebuild) {
    AssignCandidates::HomeRows rows;
    const int homes[2] = {};
    CHECK(rows.Find(&homes[0], 5) == -1);
    rows.Keep(&homes[0], 3);
    CHECK(rows.Find(&homes[0], 5) == 3);
    CHECK(rows.Find(&homes[1], 5) == -1);
    CHECK(rows.Find(&homes[0], 6) == -1);
}
