// ============================================================================
// src/ext/winter_ice/building_scan.h -- the buildings in the water, rescanned block by block (pure)
// ============================================================================
// NOT RETAIL. docs/extensions/handins/CACHE_EXTSCAN.md. No engine include (unit test:
// tests/unit/ext_building_scan_test.cpp, against the plain walk of every cell).
//
// ext.winter_ice asks the whole map for two lists once a second while there is ice: the occupied cells that
// are water or lie under the waterline (ascending), and the trading posts (in the order of their first
// cell). Read from the cell array that is 48 bytes and a component walk a cell, for an answer that is nearly
// always the last one. This keeps, per 16x16 block of cells, which cells are occupied, which of those are
// water, which are blocked, and the posts met; a block is read again only when its write clock moved
// (Game/cell_stamp.h), and when only the ground moved, the occupied land cells alone are tested again.
//
// The caller's `In`:
//   uint64_t  Stamp(x, y, w, h)   the newest write clock of the cells of a rectangle
//   uint64_t  Now()               the clock now: at or above every stamp handed out so far
//   Building* At(cell)            the building on a cell (its occupant, else its blocker), or null
//   bool      Water(cell)         the cell's terrain type is water
//   bool      Under(cell)         the ground at the cell lies under the waterline
//   bool      IsPost(building)    the building is a trading post: fixed for the building's life
// At and Water are functions of the cells, Under of the ground.
// ============================================================================
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace Ext {
namespace WinterIce {

// What the kept blocks were read from, besides the clocks.
struct ScanKey {
    const void* cells = nullptr;
    int size = 0;
    const void* heights = nullptr;
    int heightStride = 0;
    int heightGrid = 0;

    bool operator==(const ScanKey& o) const {
        return cells == o.cells && size == o.size && heights == o.heights && heightStride == o.heightStride &&
               heightGrid == o.heightGrid;
    }
};

template <class Building>
class BuildingScan {
public:
    static constexpr int kEdge = 16;   // cells: the write clock's own blocks (CellStamp::kBlockShift)

    // The lists as they stand for `key`; `groundClock` moves with every write of the ground. True when a
    // list may have changed since the last call.
    template <class In>
    bool Update(const ScanKey& key, uint64_t groundClock, In&& in) {
        const bool all = !(key == _key);
        const bool ground = all || groundClock != _groundClock;
        // Asked in every case: the first question for a new grid is what starts its clock.
        const uint64_t newest = in.Stamp(0, 0, key.size, key.size);
        if (!ground && newest <= _clock) {
            return false;
        }
        if (all) {
            Reset(key);
        }
        bool changed = all;
        for (int by = 0; by < _blocksPerRow; ++by) {
            for (int bx = 0; bx < _blocksPerRow; ++bx) {
                const int x = bx * kEdge;
                const int y = by * kEdge;
                const int w = std::min(kEdge, key.size - x);
                const int h = std::min(kEdge, key.size - y);
                const int index = by * _blocksPerRow + bx;
                if (all || in.Stamp(x, y, w, h) > _clock) {
                    changed = ReadBlock(index, x, y, w, h, in) || changed;
                } else if (ground) {
                    changed = TestGround(index, x, y, h, in) || changed;
                }
            }
        }
        _groundClock = groundClock;
        _clock = in.Now();   // no cell is written during the scan
        if (changed) {
            Merge();
        }
        return changed;
    }

    const std::vector<int>& Blocked() const {
        return _blocked;
    }
    const std::vector<Building*>& Posts() const {
        return _posts;
    }

private:
    // One bit a cell, one word a row of the block.
    struct Rows {
        uint16_t row[kEdge] = {};
    };
    struct Block {
        Rows occupied;
        Rows water;   // of the occupied ones
    };
    struct PostCell {
        int cell;    // the post's first cell in its block
        int block;
        Building* post;
    };

    void Reset(const ScanKey& key) {
        _key = key;
        _blocksPerRow = (key.size + kEdge - 1) / kEdge;
        const size_t blocks = static_cast<size_t>(_blocksPerRow) * static_cast<size_t>(_blocksPerRow);
        _blocks.assign(blocks, Block());
        _under.assign(blocks, Rows());
        _postCells.clear();
    }

    // The block's cells read again. True when its blocked cells or its posts are not what they were.
    template <class In>
    bool ReadBlock(int index, int x, int y, int w, int h, In& in) {
        Block block;
        Rows under;
        _fresh.clear();
        const Building* last = nullptr;
        for (int r = 0; r < h; ++r) {
            for (int c = 0; c < w; ++c) {
                const int cell = (y + r) * _key.size + x + c;
                Building* building = in.At(cell);
                if (building == nullptr) continue;
                const uint16_t bit = static_cast<uint16_t>(1u << c);
                block.occupied.row[r] |= bit;
                if (in.Water(cell)) {
                    block.water.row[r] |= bit;
                    under.row[r] |= bit;
                } else if (in.Under(cell)) {
                    under.row[r] |= bit;
                }
                if (building == last) continue;
                last = building;
                if (in.IsPost(building) && !Holds(_fresh, building)) {
                    _fresh.push_back(PostCell{cell, index, building});
                }
            }
        }
        _blocks[static_cast<size_t>(index)] = block;
        const bool posts = ReplacePosts(index);
        return Store(index, under) || posts;
    }

    // Only the ground moved: the occupied land cells are tested again.
    template <class In>
    bool TestGround(int index, int x, int y, int h, In& in) {
        const Block& block = _blocks[static_cast<size_t>(index)];
        Rows under = block.water;
        for (int r = 0; r < h; ++r) {
            unsigned land = static_cast<unsigned>(block.occupied.row[r]) & ~static_cast<unsigned>(block.water.row[r]);
            for (int c = 0; land != 0; ++c, land >>= 1) {
                if ((land & 1u) == 0) continue;
                if (in.Under((y + r) * _key.size + x + c)) {
                    under.row[r] |= static_cast<uint16_t>(1u << c);
                }
            }
        }
        return Store(index, under);
    }

    bool Store(int index, const Rows& under) {
        Rows& held = _under[static_cast<size_t>(index)];
        if (std::equal(under.row, under.row + kEdge, held.row)) {
            return false;
        }
        held = under;
        return true;
    }

    static bool Holds(const std::vector<PostCell>& list, const Building* post) {
        for (const PostCell& p : list) {
            if (p.post == post) return true;
        }
        return false;
    }

    // The block's posts become _fresh.
    bool ReplacePosts(int index) {
        _held.clear();
        for (const PostCell& p : _postCells) {
            if (p.block == index) _held.push_back(p);
        }
        const bool same = _held.size() == _fresh.size() &&
                          std::equal(_held.begin(), _held.end(), _fresh.begin(),
                                     [](const PostCell& a, const PostCell& b) {
                                         return a.cell == b.cell && a.post == b.post;
                                     });
        if (same) {
            return false;
        }
        _postCells.erase(std::remove_if(_postCells.begin(), _postCells.end(),
                                        [index](const PostCell& p) { return p.block == index; }),
                         _postCells.end());
        _postCells.insert(_postCells.end(), _fresh.begin(), _fresh.end());
        return true;
    }

    // The lists of the whole map, in the order the walk of every cell gives: the blocked cells ascending, a
    // post where its first cell is.
    void Merge() {
        _blocked.clear();
        for (int by = 0; by < _blocksPerRow; ++by) {
            const Rows* const blocks = _under.data() + static_cast<size_t>(by) * static_cast<size_t>(_blocksPerRow);
            for (int r = 0; r < kEdge; ++r) {
                for (int bx = 0; bx < _blocksPerRow; ++bx) {
                    unsigned bits = blocks[bx].row[r];
                    for (int c = 0; bits != 0; ++c, bits >>= 1) {
                        if ((bits & 1u) != 0) {
                            _blocked.push_back((by * kEdge + r) * _key.size + bx * kEdge + c);
                        }
                    }
                }
            }
        }
        std::sort(_postCells.begin(), _postCells.end(),
                  [](const PostCell& a, const PostCell& b) { return a.cell < b.cell; });
        _posts.clear();
        for (const PostCell& p : _postCells) {
            if (std::find(_posts.begin(), _posts.end(), p.post) == _posts.end()) {
                _posts.push_back(p.post);
            }
        }
    }

    ScanKey _key;
    uint64_t _clock = 0;
    uint64_t _groundClock = 0;
    int _blocksPerRow = 0;
    std::vector<Block> _blocks;
    std::vector<Rows> _under;   // the blocked cells: occupied, and water or under the waterline
    std::vector<PostCell> _postCells;
    std::vector<PostCell> _fresh;   // ReadBlock's and ReplacePosts' own, kept for their memory
    std::vector<PostCell> _held;
    std::vector<int> _blocked;
    std::vector<Building*> _posts;
};

}  // namespace WinterIce
}  // namespace Ext
