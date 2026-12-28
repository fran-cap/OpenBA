#pragma once
// ============================================================================
// src/game/Component/assign_candidates.h -- the employment allocator's candidates
// ============================================================================
// NOT RETAIL, the same picks by proof (docs/extensions/handins/CACHE_ASSIGN.md).
//
// Retail's PathGraph::AssignCitizens (0x1400d43b0, citizen_assign_citizens.cpp) keeps one tree
// per need of every idle citizen, ordered by (cost, citizen), and reads only its first node.
// The cost depends on the citizen's home alone, so residents of one home share a row of costs
// (one cost per need). Table keeps, per need, one entry per ROW: {cost, the row's first citizen
// still idle}. The least entry is retail's first node.
//
// A citizen is named by its RANK: its place among the idle citizens in the order of retail's
// citizen key. (cost, rank) then orders as (cost, citizen).
//
// Pure: standard C++ only (tests/unit/assign_candidates_test.cpp).
// ============================================================================
#include <cstddef>
#include <cstdint>
#include <vector>

namespace AssignCandidates {

// Map::ValidateCell (0x1400a00f0) for PathBits::Walk on two cells already read: `bit` is the
// cell's PathBits bit, `zone` its MapCell::zone. Walk holds no zoneless bit, so the mask test
// comes down to the two cells' own bits.
inline bool CellsJoined(uint32_t bitA, uint16_t zoneA, uint32_t bitB, uint16_t zoneB) {
    constexpr uint32_t kZoneless = 0x1e0;   // PathBits::Zoneless
    if (((bitA | bitB) & kZoneless) != 0) return true;
    return zoneA != 0 && zoneA == zoneB;
}

class Table {
public:
    // `costs` holds rowCount rows of needCount costs. `rowOfRank` names the row of each of the
    // idleCount citizens; every row has at least one. The arrays are not kept.
    void Build(const int32_t* costs, int32_t rowCount, int32_t needCount,
               const int32_t* rowOfRank, int32_t idleCount);

    // The need's first node: the least (cost, rank) of the citizens still idle. Read with no
    // test, as retail; the need must not have run out of citizens.
    int32_t BestCost(size_t need) const { return _bestCost[need]; }
    int32_t BestRank(size_t need) const { return _bestRank[need]; }

    // The citizen leaves every need. A need it was first in must then be advanced (or closed)
    // before its first node is read again.
    void Remove(int32_t rank);
    void Advance(size_t need);

    // The need has no seat left: from now on BestRank answers -1, no citizen.
    void Close(size_t need) { _bestRank[need] = -1; }

    // The least rank still idle, or -1. Ranks only leave, so the search never goes back.
    int32_t FirstIdle();

private:
    static void SiftDown(uint64_t* heap, int32_t size, int32_t at);
    void ReadBest(size_t need);

    int32_t _rowCount = 0;
    int32_t _firstIdle = 0;
    std::vector<uint64_t> _heaps;        // needCount min-heaps of _rowCount entries {cost, rank}
    std::vector<int32_t>  _heapSize;     // per need
    std::vector<int32_t>  _bestCost;     // per need
    std::vector<int32_t>  _bestRank;     // per need
    std::vector<int32_t>  _rowOfRank;    // per rank
    std::vector<int32_t>  _nextInRow;    // per rank: the row's next citizen, or -1
    std::vector<int32_t>  _firstInRow;   // per row: its first citizen still idle, or -1
    std::vector<uint8_t>  _idle;         // per rank
};

}  // namespace AssignCandidates
