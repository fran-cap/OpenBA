// ============================================================================
// tests/unit/assign_candidates_test.cpp -- CACHE_ASSIGN: the employment allocator's candidates
// ============================================================================
// src/game/Component/assign_candidates.{h,cpp} against a transcription of the selection in
// retail's PathGraph::AssignCitizens (0x1400d43b0, phases 4, 5A and 5B): one tree per need of
// every idle citizen in (cost, citizen) order, the citizen taken leaving every tree. The loop
// around the table is the one in citizen_assign_citizens.cpp without its writes to the world.
// docs/extensions/handins/CACHE_ASSIGN.md
// ============================================================================
#include "unit.h"
#include "Component/assign_candidates.h"
#include "Component/need_queue.h"

#include <algorithm>
#include <cstdint>
#include <random>
#include <set>
#include <utility>
#include <vector>

namespace {

struct Town {
    int needCount = 0;
    std::vector<int32_t> costs;        // rows of needCount
    std::vector<int32_t> rowOfRank;    // the citizens, in key order
    std::vector<int>     seats;        // per need; their sum never exceeds the citizens
};

// What both sides did: the (need, rank) picks, then phase 5B's order of the citizens left.
struct Outcome {
    std::vector<std::pair<int, int32_t>> picks;
    std::vector<int32_t> left;
    bool operator==(const Outcome& o) const { return picks == o.picks && left == o.left; }
};

int Score(int cost, int seats, int remaining) {
    const float filled = static_cast<float>(seats - remaining) / static_cast<float>(seats);
    return static_cast<int>(static_cast<float>(cost) * (1.0f - filled));
}

Outcome Retail(const Town& t) {
    const size_t needs = static_cast<size_t>(t.needCount);
    std::vector<std::set<std::pair<int32_t, int32_t>>> trees(needs);
    std::set<int32_t> idle;
    for (size_t rank = 0; rank < t.rowOfRank.size(); ++rank) {
        idle.insert(static_cast<int32_t>(rank));
        for (size_t n = 0; n < needs; ++n) {
            trees[n].insert({ t.costs[t.rowOfRank[rank] * needs + n], static_cast<int32_t>(rank) });
        }
    }
    std::vector<int> remaining = t.seats;
    NeedQueue::Queue queue;
    for (size_t n = 0; n < needs; ++n) {
        queue.insert(NeedQueue::Key{ Score(trees[n].begin()->first, t.seats[n], remaining[n]), n });
    }
    Outcome out;
    while (!queue.empty()) {
        const size_t need = queue.begin()->need;
        queue.erase(queue.begin());
        const int32_t rank = trees[need].begin()->second;
        out.picks.emplace_back(static_cast<int>(need), rank);
        idle.erase(rank);
        remaining[need] -= 1;
        for (size_t f = 0; f < needs; ++f) {
            if (remaining[f] == 0) continue;
            const bool wasFirst = trees[f].begin()->second == rank;
            if (wasFirst) queue.erase(NeedQueue::Key{ Score(trees[f].begin()->first, t.seats[f], remaining[f]), f });
            trees[f].erase({ t.costs[t.rowOfRank[rank] * needs + f], rank });
            if (wasFirst) queue.insert(NeedQueue::Key{ Score(trees[f].begin()->first, t.seats[f], remaining[f]), f });
        }
    }
    out.left.assign(idle.begin(), idle.end());
    return out;
}

// `table` is handed in so that one call's leftovers meet the next, as in the game.
Outcome Fast(const Town& t, AssignCandidates::Table& table) {
    const size_t needs = static_cast<size_t>(t.needCount);
    const int32_t rows = 1 + *std::max_element(t.rowOfRank.begin(), t.rowOfRank.end());
    table.Build(t.costs.data(), rows, t.needCount, t.rowOfRank.data(), static_cast<int32_t>(t.rowOfRank.size()));
    std::vector<int> remaining = t.seats;
    NeedQueue::Queue queue;
    for (size_t n = 0; n < needs; ++n) {
        queue.insert(NeedQueue::Key{ Score(table.BestCost(n), t.seats[n], remaining[n]), n });
    }
    Outcome out;
    while (!queue.empty()) {
        const size_t need = queue.begin()->need;
        queue.erase(queue.begin());
        const int32_t rank = table.BestRank(need);
        out.picks.emplace_back(static_cast<int>(need), rank);
        table.Remove(rank);
        remaining[need] -= 1;
        if (remaining[need] == 0) table.Close(need);
        for (size_t f = 0; f < needs; ++f) {
            if (table.BestRank(f) != rank) continue;
            queue.erase(NeedQueue::Key{ Score(table.BestCost(f), t.seats[f], remaining[f]), f });
            table.Advance(f);
            queue.insert(NeedQueue::Key{ Score(table.BestCost(f), t.seats[f], remaining[f]), f });
        }
    }
    for (int32_t first = table.FirstIdle(); first >= 0; first = table.FirstIdle()) {
        out.left.push_back(first);
        table.Remove(first);
    }
    return out;
}

// Map::ValidateCell (0x1400a00f0) after its two cell reads, with the pass flags of the caller.
bool RetailJoined(uint32_t passFlags, uint32_t typeDest, uint16_t zoneDest, uint32_t typeSrc, uint16_t zoneSrc) {
    const uint32_t mask = passFlags | typeDest | typeSrc;
    if ((mask & typeDest) != 0 && (mask & typeSrc) != 0) {
        if ((mask & 0x1e0) != 0) return true;
        if (zoneDest != 0 && zoneSrc != 0 && zoneDest == zoneSrc) return true;
    }
    return false;
}

}  // namespace

UNIT_TEST(assign_candidates_equal_retail_on_random_towns) {
    std::mt19937 rng(43);
    AssignCandidates::Table table;
    size_t assigned = 0;
    size_t left = 0;
    for (int town = 0; town < 4000; ++town) {
        Town t;
        const int citizens = 1 + static_cast<int>(rng() % 60);
        const int homes = 1 + static_cast<int>(rng() % citizens);
        // Few distinct costs make ties across homes the rule, not the exception.
        const uint32_t spread = 1 + rng() % (town % 2 == 0 ? 4 : 300);
        t.needCount = static_cast<int>(rng() % 24);
        std::vector<int32_t> rowOfHome(homes, -1);
        int32_t rows = 0;
        for (int c = 0; c < citizens; ++c) {
            // A row with a missed pair (cost 0 for one query) is read by one citizen alone; the
            // home's next resident makes a new one.
            int32_t& home = rowOfHome[rng() % homes];
            const bool missed = rng() % 16 == 0;
            if (home >= 0) {
                t.rowOfRank.push_back(home);
                continue;
            }
            for (int n = 0; n < t.needCount; ++n) {
                int32_t cost = static_cast<int32_t>(rng() % spread);
                if (missed && rng() % 2 == 0) cost = 0;
                if (rng() % 10 == 0) cost = 0x1000000;   // unreachable
                if (rng() % 50 == 0) cost = -1 - static_cast<int32_t>(rng() % 5);
                t.costs.push_back(cost);
            }
            if (!missed) home = rows;
            t.rowOfRank.push_back(rows++);
        }
        // The seats never outnumber the citizens (the allocator's invariant).
        int open = citizens;
        for (int n = 0; n < t.needCount && open > 0; ++n) {
            const int seats = 1 + static_cast<int>(rng() % std::min(open, 6));
            t.seats.push_back(seats);
            open -= seats;
        }
        if (static_cast<int>(t.seats.size()) < t.needCount) {
            // Too few citizens for the needs drawn: keep the staffed ones' columns.
            const int kept = static_cast<int>(t.seats.size());
            std::vector<int32_t> costs;
            for (int32_t r = 0; r < rows; ++r) {
                for (int n = 0; n < kept; ++n) costs.push_back(t.costs[r * t.needCount + n]);
            }
            t.costs = costs;
            t.needCount = kept;
        }
        const Outcome want = Retail(t);
        CHECK(Fast(t, table) == want);
        assigned += want.picks.size();
        left += want.left.size();
    }
    CHECK(assigned > 10000);
    CHECK(left > 10000);
}

UNIT_TEST(assign_candidates_equal_retail_on_every_small_town) {
    // Four citizens, every way to share homes, two needs, every cost of three, every seating.
    static const int32_t kCosts[3] = { 0, 1, 5 };
    AssignCandidates::Table table;
    int towns = 0;
    for (int homes = 0; homes < 256; ++homes) {
        Town t;
        t.needCount = 2;
        int32_t rows = 0;
        bool named = true;   // each home first appears in order, so no sharing comes twice
        for (int c = 0; c < 4; ++c) {
            const int32_t home = (homes >> (2 * c)) & 3;
            if (home > rows) named = false;
            if (home == rows) ++rows;
            t.rowOfRank.push_back(home);
        }
        if (!named) continue;
        int combinations = 1;
        for (int i = 0; i < rows * 2; ++i) combinations *= 3;
        for (int code = 0; code < combinations; ++code) {
            t.costs.clear();
            for (int i = 0, rest = code; i < rows * 2; ++i, rest /= 3) t.costs.push_back(kCosts[rest % 3]);
            for (int a = 1; a <= 3; ++a) {
                for (int b = 1; a + b <= 4; ++b) {
                    t.seats = { a, b };
                    ++towns;
                    if (Fast(t, table) == Retail(t)) continue;
                    CHECK(!"a small town differs");
                    return;
                }
            }
        }
    }
    CHECK(towns == 6 * (1 * 9 + 7 * 81 + 6 * 729 + 1 * 6561));
}

UNIT_TEST(assign_candidates_cells_joined_equals_validate_cell) {
    constexpr uint32_t kWalk = 0xe1f;   // PathBits::Walk
    for (int a = 0; a < 32; ++a) {
        for (int b = 0; b < 32; ++b) {
            for (uint16_t zoneA = 0; zoneA < 3; ++zoneA) {
                for (uint16_t zoneB = 0; zoneB < 3; ++zoneB) {
                    CHECK(AssignCandidates::CellsJoined(1u << a, zoneA, 1u << b, zoneB) ==
                          RetailJoined(kWalk, 1u << a, zoneA, 1u << b, zoneB));
                }
            }
        }
    }
}
