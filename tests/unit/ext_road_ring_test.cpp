// ============================================================================
// tests/unit/ext_road_ring_test.cpp -- ext.road_ring's block, ring and way out of a building
// ============================================================================
// src/ext/road_ring/ring.h without the game, on small maps drawn with '#' for a building.
// ============================================================================
#include "unit.h"

#include "ext/road_ring/ring.h"

#include <string>
#include <vector>

using namespace Ext::RoadRing;

namespace {

// A square map; row 0 is the first string.
struct Town {
    std::vector<std::string> rows;
    int Size() const { return static_cast<int>(rows.size()); }
    char At(int cell) const { return rows[static_cast<size_t>(cell / Size())][static_cast<size_t>(cell % Size())]; }
    int Cell(int col, int row) const { return Size() * row + col; }

    // The map with the ring round the block at (col, row) drawn in as 'o'.
    std::vector<std::string> Ringed(int col, int row) const {
        const auto taken = [this](int cell) { return At(cell) == '#'; };
        std::vector<std::string> out = rows;
        for (const int cell : RingOf(BlockOf({ Cell(col, row) }, Size(), taken), Size())) {
            out[static_cast<size_t>(cell / Size())][static_cast<size_t>(cell % Size())] = 'o';
        }
        return out;
    }
    int WayOut(int col, int row) const {
        const auto taken = [this](int cell) { return At(cell) == '#'; };
        const auto fits = [this](int cell) { return At(cell) == '.'; };
        return Beside(Cell(col, row), Size(), taken, fits);
    }
};

}  // namespace

UNIT_TEST(ext_road_ring_round_one_building) {
    const Town town{ { "......", "......", "..##..", "..##..", "......", "......" } };
    const std::vector<std::string> want{ "......", ".oooo.", ".o##o.", ".o##o.", ".oooo.", "......" };
    CHECK(town.Ringed(2, 2) == want);
    CHECK(town.Ringed(3, 3) == want);
    CHECK(town.Ringed(0, 0) == town.rows);   // nothing stands there
}

UNIT_TEST(ext_road_ring_round_a_block) {
    // two buildings side by side, a third touching with a corner, a fourth one free cell away
    const Town town{ { "........", ".###....", ".###....", "....##..", "....##..", "........", "....##..", "........" } };
    const std::vector<std::string> want{ "ooooo...", "o###o...", "o###ooo.", "oooo##o.",
                                         "...o##o.", "...oooo.", "....##..", "........" };   // it keeps to the buildings
    CHECK(town.Ringed(1, 1) == want);
}

UNIT_TEST(ext_road_ring_leaves_a_closed_yard) {
    const Town closed{ { ".......", ".#####.", ".#...#.", ".#...#.", ".#...#.", ".#####.", "......." } };
    CHECK_EQ(closed.Ringed(1, 1)[3], std::string("o#...#o"));
    // with a way in, the yard is a part of the outside
    const Town open{ { ".......", ".##.##.", ".#...#.", ".#...#.", ".#...#.", ".#####.", "......." } };
    CHECK_EQ(open.Ringed(1, 1)[1], std::string("o##o##o"));
    CHECK_EQ(open.Ringed(1, 1)[3], std::string("o#o.o#o"));
}

UNIT_TEST(ext_road_ring_stops_at_the_edge_of_the_map) {
    const Town town{ { "##..", "##..", "....", "...." } };
    const std::vector<std::string> want{ "##o.", "##o.", "ooo.", "...." };
    CHECK(town.Ringed(0, 0) == want);
    const Town last{ { "....", "....", "..##", "..##" } };
    const std::vector<std::string> far{ "....", ".ooo", ".o##", ".o##" };
    CHECK(last.Ringed(3, 3) == far);
}

UNIT_TEST(ext_road_ring_way_out_of_a_building) {
    // '~' is water: a road does not go there
    const Town town{ { ".......", ".#####.", ".#####~", ".#####~", ".#####~", ".#####.", "......." } };
    CHECK_EQ(town.WayOut(0, 0), town.Cell(0, 0));   // open ground stays
    CHECK_EQ(town.WayOut(3, 1), town.Cell(3, 0));
    CHECK_EQ(town.WayOut(1, 3), town.Cell(0, 3));
    const int out = town.WayOut(5, 3);              // the side it lies on is water
    CHECK(town.At(out) == '.');
    const Town full{ { "##", "##" } };
    CHECK_EQ(full.WayOut(1, 1), full.Cell(1, 1));   // no way out
    CHECK_EQ(Beside(-1, 2, [](int) { return true; }, [](int) { return true; }), -1);
}

UNIT_TEST(ext_road_ring_pulls_from_the_building) {
    const int size = 10;
    const std::vector<int> house = { 33, 34, 43, 44 };   // columns 3 and 4, rows 3 and 4
    CHECK_EQ(NearestOf(house, 44, size), 44);            // on it
    CHECK_EQ(NearestOf(house, 14, size), 34);            // the ground behind its roof
    CHECK_EQ(NearestOf(house, 68, size), 44);
    CHECK_EQ(NearestOf(house, 40, size), 43);
    CHECK_EQ(NearestOf(house, -1, size), 33);            // no ground under the mouse
}
