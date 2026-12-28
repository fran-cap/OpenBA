// ============================================================================
// src/ext/better_trees/tree_blocks.h -- the falling leaves' tree scan without the cell array (pure)
// ============================================================================
// NOT RETAIL. docs/extensions/handins/CACHE_EXTSCAN.md. No engine include (unit test:
// tests/unit/ext_tree_blocks_test.cpp, against the plain walk of the cells).
//
// The leaves' scan (falling_leaves.cpp ScanSlice) visits a run of map cells a frame and wants the few facts
// of the entities on them. CellBlocks keeps, per 16x16 block of cells, the entries made from its cells and
// makes them again only when the block's write clock moved (Game/cell_stamp.h); ForEach then visits the
// entries of a run of cells in ascending cell order, as the walk of the cells does.
//
// An entry may hold only what the cells and the identity of the entities on them decide (which entity, which
// component objects). Whatever else changes in a standing entity (its model, its box) is read by the visitor.
//
// TreeList is the scan's result, the fields the per-frame distance test reads apart from the rest.
// ============================================================================
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "ext/better_trees/leaf_fall.h"

namespace Ext {
namespace BetterTrees {

// `Entry` has an `int cell`. The caller's `In`:
//   uint64_t Stamp(x, y, w, h)       the newest write clock of the cells of a rectangle
//   uint64_t Now()                   the clock now: at or above every stamp handed out so far
//   bool     Make(cell, Entry& out)  the cell's entry, all but its `cell`; false for none
template <class Entry>
class CellBlocks {
public:
    static constexpr int kEdge = 16;   // cells: the write clock's own blocks (CellStamp::kBlockShift)

    void Clear() {
        _cells = nullptr;
        _size = 0;
        _perRow = 0;
        _blocks.clear();
    }

    // visit(entry) for the entries of the cells [from, to) of the size * size array at `cells`, ascending.
    template <class In, class Visit>
    void ForEach(const void* cells, int size, int from, int to, In&& in, Visit&& visit) {
        if (from >= to) return;
        if (cells != _cells || size != _size) {
            _cells = cells;
            _size = size;
            _perRow = (size + kEdge - 1) / kEdge;
            _blocks.assign(static_cast<size_t>(_perRow) * static_cast<size_t>(_perRow), Block());
        }
        const int firstRow = from / size;
        const int lastRow = (to - 1) / size;
        for (int by = firstRow / kEdge; by <= lastRow / kEdge; ++by) {
            for (int bx = 0; bx < _perRow; ++bx) {
                Refresh(by, bx, in);
            }
        }
        for (int y = firstRow; y <= lastRow; ++y) {
            const Block* const row = _blocks.data() + static_cast<size_t>(y / kEdge) * static_cast<size_t>(_perRow);
            const int r = y % kEdge;
            for (int bx = 0; bx < _perRow; ++bx) {
                const Block& block = row[bx];
                for (int i = block.rowStart[r]; i < block.rowStart[r + 1]; ++i) {
                    const Entry& entry = block.entries[static_cast<size_t>(i)];
                    if (entry.cell >= from && entry.cell < to) visit(entry);
                }
            }
        }
    }

private:
    struct Block {
        uint64_t clock = 0;
        bool made = false;
        uint16_t rowStart[kEdge + 1] = {};   // entries[rowStart[r], rowStart[r + 1]) stand in the block's row r
        std::vector<Entry> entries;
    };

    template <class In>
    void Refresh(int by, int bx, In& in) {
        Block& block = _blocks[static_cast<size_t>(by) * static_cast<size_t>(_perRow) + static_cast<size_t>(bx)];
        const int x = bx * kEdge;
        const int y = by * kEdge;
        const int w = std::min(kEdge, _size - x);
        const int h = std::min(kEdge, _size - y);
        const uint64_t stamp = in.Stamp(x, y, w, h);
        if (block.made && stamp <= block.clock) return;
        block.entries.clear();
        for (int r = 0; r < kEdge; ++r) {
            block.rowStart[r] = static_cast<uint16_t>(block.entries.size());
            for (int c = 0; r < h && c < w; ++c) {
                const int cell = (y + r) * _size + x + c;
                Entry entry{};
                if (!in.Make(cell, entry)) continue;
                entry.cell = cell;
                block.entries.push_back(entry);
            }
        }
        block.rowStart[kEdge] = static_cast<uint16_t>(block.entries.size());
        block.clock = in.Now();   // no cell is written during the scan
        block.made = true;
    }

    const void* _cells = nullptr;
    int _size = 0;
    int _perRow = 0;
    std::vector<Block> _blocks;
};

// The trees of a scan in the order they were met: LeafFall::Tree in two arrays.
class TreeList {
public:
    struct Spot {
        float x, y;
        float baseZ;
    };
    struct Crown {
        float box[6];
    };

    void Clear() {
        _spots.clear();
        _crowns.clear();
    }
    void Swap(TreeList& other) {
        _spots.swap(other._spots);
        _crowns.swap(other._crowns);
    }
    size_t Size() const {
        return _spots.size();
    }
    const std::vector<Spot>& Spots() const {
        return _spots;
    }
    LeafFall::Tree At(size_t i) const {
        LeafFall::Tree tree;
        tree.x = _spots[i].x;
        tree.y = _spots[i].y;
        tree.baseZ = _spots[i].baseZ;
        std::copy(_crowns[i].box, _crowns[i].box + 6, tree.crown);
        return tree;
    }

    bool operator==(const TreeList& o) const {
        auto spot = [](const Spot& a, const Spot& b) { return a.x == b.x && a.y == b.y && a.baseZ == b.baseZ; };
        auto crown = [](const Crown& a, const Crown& b) { return std::equal(a.box, a.box + 6, b.box); };
        return std::equal(_spots.begin(), _spots.end(), o._spots.begin(), o._spots.end(), spot) &&
               std::equal(_crowns.begin(), _crowns.end(), o._crowns.begin(), o._crowns.end(), crown);
    }

    // One tree per entity (a footprint may cover several neighbouring cells): a tree that stands where one
    // of the last eight does is that tree.
    void Add(const LeafFall::Tree& tree) {
        for (size_t k = _spots.size() > 8 ? _spots.size() - 8 : 0; k < _spots.size(); ++k) {
            if (_spots[k].x == tree.x && _spots[k].y == tree.y) return;
        }
        _spots.push_back(Spot{tree.x, tree.y, tree.baseZ});
        Crown crown;
        std::copy(tree.crown, tree.crown + 6, crown.box);
        _crowns.push_back(crown);
    }

private:
    std::vector<Spot> _spots;
    std::vector<Crown> _crowns;
};

}  // namespace BetterTrees
}  // namespace Ext
