// src/game/Component/assign_candidates.cpp -- NOT RETAIL: the employment allocator's candidates
// (assign_candidates.h, docs/extensions/handins/CACHE_ASSIGN.md).
#include "Component/assign_candidates.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace AssignCandidates {

namespace {

// Costs order as signed ints, so the sign bit is flipped for the unsigned compare.
inline uint64_t Entry(int32_t cost, int32_t rank) {
    const uint64_t high = static_cast<uint32_t>(cost) ^ 0x80000000u;
    return (high << 32) | static_cast<uint32_t>(rank);
}

inline int32_t CostOf(uint64_t entry) {
    return static_cast<int32_t>(static_cast<uint32_t>(entry >> 32) ^ 0x80000000u);
}

inline int32_t RankOf(uint64_t entry) {
    return static_cast<int32_t>(static_cast<uint32_t>(entry));
}

}  // namespace

void Table::SiftDown(uint64_t* heap, int32_t size, int32_t at) {
    const uint64_t moved = heap[at];
    for (;;) {
        int32_t child = 2 * at + 1;
        if (child >= size) break;
        if (child + 1 < size && heap[child + 1] < heap[child]) ++child;
        if (moved < heap[child]) break;
        heap[at] = heap[child];
        at = child;
    }
    heap[at] = moved;
}

void Table::ReadBest(size_t need) {
    const uint64_t best = _heaps[need * static_cast<size_t>(_rowCount)];
    _bestCost[need] = CostOf(best);
    _bestRank[need] = RankOf(best);
}

void Table::Build(const int32_t* costs, int32_t rowCount, int32_t needCount,
                  const int32_t* rowOfRank, int32_t idleCount) {
#ifdef _DEBUG
    // Needs with no row to seat them from: ReadBest would read an empty heap (see Advance).
    if (needCount > 0 && rowCount <= 0) {
        std::fprintf(stderr, "[AssignCandidates] Build: %d needs and no row\n", needCount);
        std::abort();
    }
#endif
    _rowCount = rowCount;
    _firstIdle = 0;
    _idle.assign(static_cast<size_t>(idleCount), 1);
    _rowOfRank.assign(rowOfRank, rowOfRank + idleCount);
    _nextInRow.resize(static_cast<size_t>(idleCount));
    _firstInRow.assign(static_cast<size_t>(rowCount), -1);
    for (int32_t rank = idleCount - 1; rank >= 0; --rank) {
        const int32_t row = rowOfRank[rank];
        _nextInRow[rank] = _firstInRow[row];
        _firstInRow[row] = rank;
    }

    const size_t rows = static_cast<size_t>(rowCount);
    const size_t needs = static_cast<size_t>(needCount);
    _heaps.resize(needs * rows);
    _heapSize.assign(needs, rowCount);
    _bestCost.resize(needs);
    _bestRank.resize(needs);

    // Rows to columns, a cache line of each row (16 costs) at a time.
    constexpr size_t kBlock = 16;
    for (size_t first = 0; first < needs; first += kBlock) {
        const size_t last = std::min(first + kBlock, needs);
        for (size_t row = 0; row < rows; ++row) {
            const int32_t* line = costs + row * needs;
            const int32_t rank = _firstInRow[row];
            for (size_t need = first; need < last; ++need) {
                _heaps[need * rows + row] = Entry(line[need], rank);
            }
        }
        for (size_t need = first; need < last; ++need) {
            uint64_t* heap = _heaps.data() + need * rows;
            for (int32_t at = rowCount / 2 - 1; at >= 0; --at) {
                SiftDown(heap, rowCount, at);
            }
            ReadBest(need);
        }
    }
}

void Table::Remove(int32_t rank) {
    _idle[rank] = 0;
    int32_t& first = _firstInRow[_rowOfRank[rank]];
    while (first >= 0 && _idle[first] == 0) {
        first = _nextInRow[first];
    }
}

// An entry may name a citizen that has left. It is then too small, never too large (a row's
// first idle rank only grows and its cost is fixed), so once the least entry names its row's
// first idle citizen, it is the least of all.
void Table::Advance(size_t need) {
    uint64_t* heap = _heaps.data() + need * static_cast<size_t>(_rowCount);
    int32_t& size = _heapSize[need];
    while (size > 0) {
        const int32_t rank = RankOf(heap[0]);
        const int32_t first = _firstInRow[_rowOfRank[rank]];
        if (first == rank) break;
        if (first >= 0) {
            heap[0] = Entry(CostOf(heap[0]), first);
        } else {
            --size;
            heap[0] = heap[size];
        }
        SiftDown(heap, size, 0);
    }
#ifdef _DEBUG
    // A need with seats left and no idle citizen: AssignCitizens' counts say it cannot happen. The
    // std::set this replaces read past its end there (retail reads null+0x10); ReadBest below would
    // hand back the citizen just removed instead, and a broken count would pass unseen.
    if (size == 0) {
        std::fprintf(stderr, "[AssignCandidates] Advance: need %zu has no idle citizen left\n", need);
        std::abort();
    }
#endif
    ReadBest(need);
}

int32_t Table::FirstIdle() {
    const int32_t count = static_cast<int32_t>(_idle.size());
    while (_firstIdle < count && _idle[_firstIdle] == 0) {
        ++_firstIdle;
    }
    return _firstIdle < count ? _firstIdle : -1;
}

}  // namespace AssignCandidates
