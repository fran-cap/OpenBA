#pragma once
// ============================================================================
// src/game/Component/home_rows.h -- when a home's row of commute costs may be shared
// ============================================================================
// NOT RETAIL, the same costs by proof (docs/extensions/handins/CACHE_ASSIGN.md).
//
// Retail's PathGraph::AssignCitizens (0x1400d43b0) asks PathGraph::RegionPairCost (0x1400d6060)
// for every idle citizen x need, and each ask reads the two cells' region ids again. Two things
// make a later ask of the same two cells answer differently:
//   * the pair was MISSED: the ask answers 0 and stores the cost for the next one;
//   * the region ids CHANGED: a missed pair is searched, the search first rebuilds the map blocks
//     whose terrain changed (RegionGraph::Flush 0x1400a8a90), and that gives their cells new ids.
// So a row with a missed pair answers for one citizen, and no row made before a rebuild is used
// after it. `changes` below counts the rebuilds (RegionSearch::Stats().graphChanges).
//
// Pure: standard C++ only (tests/unit/home_rows_test.cpp).
// ============================================================================
#include <cstddef>
#include <cstdint>
#include <unordered_map>

namespace AssignCandidates {

// The rows made so far, by home. Looked up only, never walked.
class HomeRows {
public:
    void Clear() { _rows.clear(); }

    // The row a citizen of `home` may share, or -1: make one.
    int32_t Find(const void* home, long long changes) {
        if (changes != _changes) {
            _rows.clear();
            _changes = changes;
        }
        const auto it = _rows.find(home);
        return it == _rows.end() ? -1 : it->second;
    }

    // The home's next residents share `row`. Only for a row FillRow called lasting, whose Find
    // came just before.
    void Keep(const void* home, int32_t row) { _rows[home] = row; }

private:
    std::unordered_map<const void*, int32_t> _rows;
    long long _changes = -1;
};

// One row: the cost from `fromCell` to each need, in need order. `graph.Refresh()` reads the needs'
// region ids again if they may have changed; `graph.Cost(fromCell, need, missed)` is one ask.
// Returns false when a pair was missed: the row then answers for this one citizen only.
template <class Graph>
bool FillRow(Graph& graph, int32_t fromCell, size_t needCount, int32_t* row) {
    graph.Refresh();
    bool lasting = true;
    for (size_t need = 0; need < needCount; ++need) {
        bool missed = false;
        row[need] = graph.Cost(fromCell, need, missed);
        if (!missed) continue;
        lasting = false;
        graph.Refresh();   // the missed pair's search may have rebuilt regions
    }
    return lasting;
}

}  // namespace AssignCandidates
