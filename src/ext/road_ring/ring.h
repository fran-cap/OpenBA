#pragma once
// ============================================================================
// src/ext/road_ring/ring.h -- ext.road_ring's pure part: a block of buildings, the ring round it, the way out
// ============================================================================
// NOT RETAIL. docs/extensions/handins/ROADRING.md. Standard C++, no engine. Cells are map cell numbers
// (size * row + col); `taken(cell)` says whether a building, a field or a pasture stands on one.
// ============================================================================

#include <algorithm>
#include <cstddef>
#include <vector>

namespace Ext {
namespace RoadRing {

constexpr size_t kLargestBlock = 40000;   // cells; more is no block any more

// Every cell that belongs together with `seeds`: buildings that touch, by a side or by a corner, are one block.
// Empty when it is larger than kLargestBlock.
template <class Taken>
std::vector<int> BlockOf(const std::vector<int>& seeds, int size, Taken taken) {
    std::vector<int> block;
    std::vector<char> seen(static_cast<size_t>(size) * static_cast<size_t>(size), 0);
    const auto look = [&](int cell) {
        char& known = seen[static_cast<size_t>(cell)];
        if (known == 0 && taken(cell)) block.push_back(cell);
        known = 1;
    };
    for (const int seed : seeds) look(seed);
    for (size_t next = 0; next < block.size(); ++next) {
        if (block.size() > kLargestBlock) return {};
        const int col = block[next] % size;
        const int row = block[next] / size;
        for (int r = std::max(row - 1, 0); r <= std::min(row + 1, size - 1); ++r) {
            for (int c = std::max(col - 1, 0); c <= std::min(col + 1, size - 1); ++c) look(size * r + c);
        }
    }
    return block;
}

// The closed ring of cells round the block, corners included, in the order of their numbers. A yard the block
// closes off on all sides gets none, and what would lie off the map is left out.
inline std::vector<int> RingOf(const std::vector<int>& block, int size) {
    std::vector<int> ring;
    if (block.empty()) return ring;
    int col0 = size, row0 = size, col1 = -1, row1 = -1;
    for (const int cell : block) {
        col0 = std::min(col0, cell % size);
        col1 = std::max(col1, cell % size);
        row0 = std::min(row0, cell / size);
        row1 = std::max(row1, cell / size);
    }
    // a window two cells wider than the block (its outermost cells are always outside), on its own numbers
    const int left = col0 - 2;
    const int top = row0 - 2;
    const int cols = col1 - col0 + 5;
    const int rows = row1 - row0 + 5;
    enum : unsigned char { kUnknown, kBlock, kOutside };
    std::vector<unsigned char> window(static_cast<size_t>(cols) * static_cast<size_t>(rows), kUnknown);
    const auto at = [&](int c, int r) -> unsigned char& {
        return window[static_cast<size_t>(cols) * static_cast<size_t>(r) + static_cast<size_t>(c)];
    };
    for (const int cell : block) at(cell % size - left, cell / size - top) = kBlock;
    std::vector<int> open{ 0 };
    at(0, 0) = kOutside;
    while (!open.empty()) {
        const int c = open.back() % cols;
        const int r = open.back() / cols;
        open.pop_back();
        const int next[4][2] = { { c - 1, r }, { c + 1, r }, { c, r - 1 }, { c, r + 1 } };
        for (const auto& n : next) {
            if (n[0] < 0 || n[0] >= cols || n[1] < 0 || n[1] >= rows || at(n[0], n[1]) != kUnknown) continue;
            at(n[0], n[1]) = kOutside;
            open.push_back(cols * n[1] + n[0]);
        }
    }
    for (int r = 1; r < rows - 1; ++r) {
        for (int c = 1; c < cols - 1; ++c) {
            if (at(c, r) != kOutside) continue;
            bool touches = false;
            for (int dr = -1; dr <= 1; ++dr) {
                for (int dc = -1; dc <= 1; ++dc) touches = touches || at(c + dc, r + dr) == kBlock;
            }
            const int col = left + c;
            const int row = top + r;
            if (touches && col >= 0 && col < size && row >= 0 && row < size) ring.push_back(size * row + col);
        }
    }
    return ring;
}

// The one of `cells` (not empty) that is nearest to `cell`: `cell` itself when it is one of them, the first when
// `cell` is off the map.
inline int NearestOf(const std::vector<int>& cells, int cell, int size) {
    if (cell < 0) return cells.front();
    const auto away = [&](int other) {
        const int cols = other % size - cell % size;
        const int rows = other / size - cell / size;
        return cols * cols + rows * rows;
    };
    return *std::min_element(cells.begin(), cells.end(), [&](int a, int b) { return away(a) < away(b); });
}

// The nearest cell beside the building on `cell` that `fits` a road, going over taken cells only; `cell` itself
// when nothing stands on it, or when there is no such cell.
template <class Taken, class Fits>
int Beside(int cell, int size, Taken taken, Fits fits) {
    if (cell < 0 || !taken(cell)) return cell;
    std::vector<int> queue{ cell };
    std::vector<char> seen(static_cast<size_t>(size) * static_cast<size_t>(size), 0);
    seen[static_cast<size_t>(cell)] = 1;
    for (size_t next = 0; next < queue.size() && queue.size() < kLargestBlock; ++next) {
        const int col = queue[next] % size;
        const int row = queue[next] / size;
        const int around[4][2] = { { col, row - 1 }, { col - 1, row }, { col + 1, row }, { col, row + 1 } };
        for (const auto& n : around) {
            if (n[0] < 0 || n[0] >= size || n[1] < 0 || n[1] >= size) continue;
            const int other = size * n[1] + n[0];
            if (seen[static_cast<size_t>(other)] != 0) continue;
            seen[static_cast<size_t>(other)] = 1;
            if (taken(other)) {
                queue.push_back(other);
            } else if (fits(other)) {
                return other;
            }
        }
    }
    return cell;
}

}  // namespace RoadRing
}  // namespace Ext
