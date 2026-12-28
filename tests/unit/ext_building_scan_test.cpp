// ============================================================================
// tests/unit/ext_building_scan_test.cpp -- CACHE_EXTSCAN: ext.winter_ice's scan by blocks
// ============================================================================
// src/ext/winter_ice/building_scan.h over the real CellStamp clock, against a transcription of
// winter_ice.cpp's CollectBuildings (the walk of every cell). docs/extensions/handins/CACHE_EXTSCAN.md
// ============================================================================
#include "unit.h"
#include "ext/winter_ice/building_scan.h"
#include "Game/cell_stamp.h"

#include <cstdint>
#include <random>
#include <vector>

namespace {

struct Building {
    bool post;
};

struct Cell {   // MapCell's stride, the fields the scan reads
    Building* blocker = nullptr;
    Building* occupant = nullptr;
    bool water = false;
    uint8_t rest[31] = {};
};
static_assert(sizeof(Cell) == CellStamp::kCellStride);

const MapCell* AsMap(const Cell* cells) {
    return reinterpret_cast<const MapCell*>(cells);   // the clock uses the address only
}

struct World {
    int size = 0;
    std::vector<Cell> cells;
    std::vector<int> ground;   // below 0: under the waterline
    uint64_t groundClock = 1;
};

struct In {
    const World& w;
    long long& reads;

    uint64_t Stamp(int x, int y, int cw, int ch) const {
        return CellStamp::RectStamp(AsMap(w.cells.data()), w.size, x, y, cw, ch);
    }
    uint64_t Now() const { return CellStamp::Now(); }
    Building* At(int cell) const {
        ++reads;
        const Cell& c = w.cells[static_cast<size_t>(cell)];
        return c.occupant != nullptr ? c.occupant : c.blocker;
    }
    bool Water(int cell) const { return w.cells[static_cast<size_t>(cell)].water; }
    bool Under(int cell) const { return w.ground[static_cast<size_t>(cell)] < 0; }
    bool IsPost(const Building* b) const { return b->post; }
};

// CollectBuildings, cell for cell.
void Walk(const World& w, std::vector<int>& blocked, std::vector<Building*>& posts) {
    const Building* lastEntity = nullptr;
    bool lastIsPost = false;
    for (int i = 0; i < w.size * w.size; ++i) {
        const Cell& c = w.cells[static_cast<size_t>(i)];
        Building* building = c.occupant;
        if (building == nullptr) building = c.blocker;
        if (building == nullptr) continue;
        if (c.water || w.ground[static_cast<size_t>(i)] < 0) blocked.push_back(i);
        if (building != lastEntity) {
            lastEntity = building;
            lastIsPost = building->post;
            if (lastIsPost) {
                bool seen = false;
                for (const Building* p : posts) seen = seen || p == building;
                if (!seen) posts.push_back(building);
            }
        }
    }
}

using Scan = Ext::WinterIce::BuildingScan<Building>;

Ext::WinterIce::ScanKey KeyOf(const World& w) {
    Ext::WinterIce::ScanKey key;
    key.cells = w.cells.data();
    key.size = w.size;
    key.heights = w.ground.data();
    key.heightStride = w.size;
    key.heightGrid = w.size;
    return key;
}

// One update; true when both lists are the walk's.
bool Agrees(Scan& scan, const World& w, long long& reads, bool* changed = nullptr) {
    const bool moved = scan.Update(KeyOf(w), w.groundClock, In{w, reads});
    if (changed != nullptr) *changed = moved;
    std::vector<int> blocked;
    std::vector<Building*> posts;
    Walk(w, blocked, posts);
    return blocked == scan.Blocked() && posts == scan.Posts();
}

}  // namespace

UNIT_TEST(building_scan_equals_the_walk_on_random_edits) {
    std::mt19937 rng(20160);
    std::vector<Building> pool(40);
    for (size_t i = 0; i < pool.size(); ++i) pool[i].post = i < 6;
    int wrong = 0;
    int still = 0;
    for (int map = 0; map < 60; ++map) {
        CellStamp::Invalidate();   // a new grid: maptilegrid.cpp
        World w;
        w.size = 1 + static_cast<int>(rng() % 70);
        const size_t count = static_cast<size_t>(w.size) * static_cast<size_t>(w.size);
        w.cells.resize(count);
        w.ground.resize(count);
        for (size_t i = 0; i < count; ++i) {
            w.cells[i].water = rng() % 4 == 0;
            w.ground[i] = static_cast<int>(rng() % 5) - 1;
            if (rng() % 3 == 0) w.cells[i].occupant = &pool[rng() % pool.size()];
            if (rng() % 9 == 0) w.cells[i].blocker = &pool[rng() % pool.size()];
        }
        Scan scan;
        long long reads = 0;
        for (int step = 0; step < 60; ++step) {
            const int cellWrites = static_cast<int>(rng() % 4);
            for (int k = 0; k < cellWrites; ++k) {
                // a footprint: a few cells of a row, across a block's edge or not
                const int at = static_cast<int>(rng() % count);
                Building* const b = rng() % 3 == 0 ? nullptr : &pool[rng() % pool.size()];
                const uint32_t field = rng() % 3;
                for (int i = at; i < at + 5 && i < static_cast<int>(count); ++i) {
                    Cell& c = w.cells[static_cast<size_t>(i)];
                    if (field == 0) c.blocker = b;
                    if (field == 1) c.occupant = b;
                    if (field == 2) c.water = !c.water;
                    CellStamp::NoteWrite(AsMap(&c));
                }
            }
            if (rng() % 4 == 0) {
                w.ground[rng() % count] = static_cast<int>(rng() % 5) - 1;
                ++w.groundClock;
            }
            if (rng() % 8 == 0) ++w.groundClock;   // a floor was laid: the clock moves, the ground does not
            if (rng() % 25 == 0) {                 // the cells streamed in anew at the same address
                for (Cell& c : w.cells) c.occupant = rng() % 2 == 0 ? nullptr : &pool[rng() % pool.size()];
                CellStamp::Invalidate();
            }
            bool changed = false;
            if (!Agrees(scan, w, reads, &changed)) ++wrong;
            if (!changed) ++still;
        }
    }
    CHECK_EQ(wrong, 0);
    CHECK(still > 100);
    CellStamp::Invalidate();
}

UNIT_TEST(building_scan_equals_the_walk_on_every_small_map) {
    // Every 2 x 2 map whose cells are empty, or hold one of two posts or a house, on dry land, on water or
    // under the waterline; each reached from the one before by writing the cells that differ.
    Building pool[3] = {{true}, {true}, {false}};
    CellStamp::Invalidate();
    World w;
    w.size = 2;
    w.cells.resize(4);
    w.ground.resize(4, 0);
    Scan scan;
    long long reads = 0;
    int wrong = 0;
    for (int code = 0; code < 10 * 10 * 10 * 10; ++code) {
        int rest = code;
        for (size_t i = 0; i < 4; ++i, rest /= 10) {
            const int state = rest % 10;   // 0 empty, else building (state - 1) / 3 on ground (state - 1) % 3
            Building* const b = state == 0 ? nullptr : &pool[(state - 1) / 3];
            const bool water = state != 0 && (state - 1) % 3 == 1;
            const int ground = state != 0 && (state - 1) % 3 == 2 ? -1 : 0;
            Cell& c = w.cells[i];
            if (c.occupant != b || c.water != water) {
                c.occupant = b;
                c.water = water;
                CellStamp::NoteWrite(AsMap(&c));
            }
            if (w.ground[i] != ground) {
                w.ground[i] = ground;
                ++w.groundClock;
            }
        }
        if (!Agrees(scan, w, reads)) ++wrong;
    }
    CHECK_EQ(wrong, 0);
    CellStamp::Invalidate();
}

UNIT_TEST(building_scan_reads_only_what_was_written) {
    CellStamp::Invalidate();
    Building house{false};
    Building dock{true};
    World w;
    w.size = 64;
    w.cells.resize(64 * 64);
    w.ground.resize(64 * 64, 1);
    for (size_t i = 0; i < w.cells.size(); i += 3) w.cells[i].occupant = &house;
    Scan scan;
    long long reads = 0;
    CHECK(Agrees(scan, w, reads));
    CHECK_EQ(reads, 64ll * 64);
    reads = 0;
    bool changed = true;
    CHECK(Agrees(scan, w, reads, &changed));   // nothing written: no cell is read
    CHECK_EQ(reads, 0ll);
    CHECK(!changed);
    w.ground[3] = -1;
    ++w.groundClock;
    CHECK(Agrees(scan, w, reads, &changed));   // the ground alone: no cell either
    CHECK_EQ(reads, 0ll);
    CHECK(changed);
    w.cells[20 * 64 + 40].occupant = &dock;
    CellStamp::NoteWrite(AsMap(&w.cells[20 * 64 + 40]));
    CHECK(Agrees(scan, w, reads, &changed));   // one block
    CHECK_EQ(reads, 256ll);
    CHECK(changed);
    CHECK_EQ(scan.Posts().size(), static_cast<size_t>(1));
    // The writer hooks are the contract: a write that tells the clock nothing is not seen.
    w.cells[20 * 64 + 40].occupant = nullptr;
    CHECK(!Agrees(scan, w, reads));
    CellStamp::Invalidate();
}
