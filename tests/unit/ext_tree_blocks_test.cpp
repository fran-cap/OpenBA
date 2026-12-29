// ============================================================================
// tests/unit/ext_tree_blocks_test.cpp -- CACHE_EXTSCAN: the falling leaves' tree scan by blocks
// ============================================================================
// src/ext/better_trees/tree_blocks.h over the real CellStamp clock, against a transcription of the walk
// falling_leaves.cpp's ScanSlice made of the cells. docs/extensions/handins/CACHE_EXTSCAN.md
// ============================================================================
#include "unit.h"
#include "ext/better_trees/tree_blocks.h"
#include "Game/cell_stamp.h"

#include <cstdint>
#include <random>
#include <vector>

namespace {

using Ext::BetterTrees::CellBlocks;
using Ext::BetterTrees::TreeList;
using Ext::BetterTrees::LeafFall::Tree;

struct Thing {   // an entity: what never changes in it, and what does
    bool resource = false;
    bool model = false;
    bool deciduous = false;
    Tree tree{};
};

struct Cell {   // MapCell's stride
    void* blocker = nullptr;
    Thing* occupant = nullptr;
    uint8_t rest[32] = {};
};
static_assert(sizeof(Cell) == CellStamp::kCellStride);

const MapCell* AsMap(const Cell* cells) {
    return reinterpret_cast<const MapCell*>(cells);   // the clock uses the address only
}

struct Entry {
    int cell = 0;
    const Thing* thing = nullptr;
};

struct In {
    const Cell* cells;
    int size;
    long long& reads;

    uint64_t Stamp(int x, int y, int w, int h) const {
        return CellStamp::RectStamp(AsMap(cells), size, x, y, w, h);
    }
    uint64_t Now() const { return CellStamp::Now(); }
    bool Make(int cell, Entry& out) const {
        ++reads;
        out.thing = cells[cell].occupant;
        return out.thing != nullptr && out.thing->resource && out.thing->model;
    }
};

// The walk of the cells [from, to) as it was, its list of the last eight included.
void Walk(const std::vector<Cell>& cells, int from, int to, std::vector<Tree>& out) {
    for (int i = from; i < to; ++i) {
        const Thing* e = cells[static_cast<size_t>(i)].occupant;
        if (e == nullptr || !e->resource || !e->model || !e->deciduous) continue;
        const Tree& tree = e->tree;
        if (tree.crown[5] <= tree.crown[2]) continue;
        bool dup = false;
        for (size_t k = out.size() > 8 ? out.size() - 8 : 0; k < out.size(); ++k) {
            if (out[k].x == tree.x && out[k].y == tree.y) dup = true;
        }
        if (!dup) out.push_back(tree);
    }
}

bool Same(const std::vector<Tree>& want, const TreeList& got) {
    if (want.size() != got.Size() || got.Spots().size() != want.size()) return false;
    for (size_t i = 0; i < want.size(); ++i) {
        const Tree t = got.At(i);
        if (t.x != want[i].x || t.y != want[i].y || t.baseZ != want[i].baseZ) return false;
        for (int k = 0; k < 6; ++k) {
            if (t.crown[k] != want[i].crown[k]) return false;
        }
    }
    return true;
}

}  // namespace

UNIT_TEST(tree_blocks_equal_the_walk_on_random_edits) {
    std::mt19937 rng(18160);
    int wrong = 0;
    long long reads = 0;
    CellBlocks<Entry> blocks;   // one for all the maps: a new array is told by its address, size or clock
    for (int map = 0; map < 40; ++map) {
        CellStamp::Invalidate();
        const int size = 1 + static_cast<int>(rng() % 80);
        const int count = size * size;
        std::vector<Thing> things(60);
        for (Thing& t : things) {
            t.resource = rng() % 5 != 0;
            t.model = rng() % 6 != 0;
            t.deciduous = rng() % 4 != 0;
            t.tree.x = static_cast<float>(rng() % 20);
            t.tree.y = static_cast<float>(rng() % 3);
            t.tree.crown[5] = static_cast<float>(rng() % 4);
        }
        std::vector<Cell> cells(static_cast<size_t>(count));
        for (Cell& c : cells) {
            if (rng() % 2 == 0) c.occupant = &things[rng() % things.size()];
        }
        constexpr int kSlices = 16;
        const int per = (count + kSlices - 1) / kSlices;
        for (int pass = 0; pass < 12; ++pass) {
            TreeList got;
            std::vector<Tree> want;
            for (int slice = 0; slice < kSlices; ++slice) {
                // between two frames: cells written, and trees grown (no cell write)
                for (uint32_t k = rng() % 3; k > 0; --k) {
                    Cell& c = cells[rng() % cells.size()];
                    c.occupant = rng() % 2 == 0 ? nullptr : &things[rng() % things.size()];
                    CellStamp::NoteWrite(AsMap(&c));
                }
                Thing& grown = things[rng() % things.size()];
                grown.tree.crown[5] = static_cast<float>(rng() % 4);
                grown.deciduous = rng() % 4 != 0;
                const int from = slice * per;
                const int to = from + per < count ? from + per : count;
                blocks.ForEach(cells.data(), size, from, to, In{cells.data(), size, reads}, [&](const Entry& e) {
                    if (!e.thing->deciduous || e.thing->tree.crown[5] <= e.thing->tree.crown[2]) return;
                    got.Add(e.thing->tree);
                });
                Walk(cells, from, to, want);
                if (!Same(want, got)) ++wrong;
            }
        }
    }
    CHECK_EQ(wrong, 0);
    CellStamp::Invalidate();
}

UNIT_TEST(tree_blocks_read_only_what_was_written) {
    CellStamp::Invalidate();
    Thing tree;
    tree.resource = true;
    tree.model = true;
    constexpr int kSize = 64;
    std::vector<Cell> cells(kSize * kSize);
    for (Cell& c : cells) c.occupant = &tree;
    CellBlocks<Entry> blocks;
    long long reads = 0;
    long long visits = 0;
    const auto pass = [&]() {
        reads = 0;
        visits = 0;
        blocks.ForEach(cells.data(), kSize, 0, kSize * kSize, In{cells.data(), kSize, reads},
                       [&](const Entry&) { ++visits; });
    };
    pass();
    CHECK_EQ(reads, 64ll * 64);
    pass();
    CHECK_EQ(reads, 0ll);
    CHECK_EQ(visits, 64ll * 64);
    cells[1000].occupant = nullptr;
    CellStamp::NoteWrite(AsMap(&cells[1000]));
    pass();
    CHECK_EQ(reads, 256ll);
    CHECK_EQ(visits, 64ll * 64 - 1);
    CellStamp::Invalidate();
}

UNIT_TEST(tree_blocks_visit_any_run_of_cells_in_order) {
    // Every run [from, to) of small maps, an entry on every other cell or so.
    int wrong = 0;
    Thing tree;
    tree.resource = true;
    tree.model = true;
    for (const int size : {1, 3, 17, 20}) {
        CellStamp::Invalidate();
        const int count = size * size;
        std::vector<Cell> cells(static_cast<size_t>(count));
        for (int i = 0; i < count; ++i) {
            if (i * 7 % 5 < 3) cells[static_cast<size_t>(i)].occupant = &tree;
        }
        CellBlocks<Entry> blocks;
        long long reads = 0;
        const int stride = count > 100 ? 11 : 1;
        for (int from = 0; from <= count; from += stride) {
            for (int to = from; to <= count; to += stride) {
                std::vector<int> got;
                blocks.ForEach(cells.data(), size, from, to, In{cells.data(), size, reads},
                               [&](const Entry& e) { got.push_back(e.cell); });
                std::vector<int> want;
                for (int i = from; i < to; ++i) {
                    if (cells[static_cast<size_t>(i)].occupant != nullptr) want.push_back(i);
                }
                if (got != want) ++wrong;
            }
        }
        CHECK_EQ(reads, static_cast<long long>(count));   // each cell once, no matter how many runs
    }
    CHECK_EQ(wrong, 0);
    CellStamp::Invalidate();
}
