// ============================================================================
// tests/unit/ext_remove_tool_test.cpp -- ext.remove_tool: what a tile is, and the game's tool for it
// ============================================================================
// src/ext/remove_tool/kinds.h without the game.
// ============================================================================
#include "unit.h"

#include "ext/remove_tool/kinds.h"

#include <vector>

using namespace Ext::RemoveTool;

namespace {

Offer For(bool resources, bool roads, bool buildings, size_t kinds = 0, bool other = false) {
    Offer o;
    o.resources = resources;
    o.roads = roads;
    o.buildings = buildings;
    o.resourceKinds = kinds;
    o.other = other;
    return o;
}

}  // namespace

UNIT_TEST(ext_remove_tool_kind_of_a_tile) {
    Tile tile;
    CHECK(KindOf(tile) == Kind::Resource);   // the ground between the trees too
    tile.road = true;
    CHECK(KindOf(tile) == Kind::Road);
    tile.building = true;   // a bridge
    CHECK(KindOf(tile) == Kind::Building);
}

UNIT_TEST(ext_remove_tool_picks_the_games_tools) {
    // the toolbar's: cancel, priority, buildings, trees, stone, iron, every resource, roads
    const std::vector<Offer> offers = {
        For(true, true, true, 0, true), For(true, false, false, 0, true), For(false, false, true),
        For(true, false, false, 1),     For(true, false, false, 1),       For(true, false, false, 1),
        For(true, false, false),        For(false, true, false),
    };
    CHECK_EQ(PickOffer(offers, Kind::Building), 2);
    CHECK_EQ(PickOffer(offers, Kind::Resource), 6);
    CHECK_EQ(PickOffer(offers, Kind::Road), 7);
}

UNIT_TEST(ext_remove_tool_makes_do_with_what_is_there) {
    // a tool that takes more than one kind would take what the player did not start on
    const std::vector<Offer> offers = { For(true, true, true), For(true, false, false, 1), For(true, false, false, 2) };
    CHECK_EQ(PickOffer(offers, Kind::Resource), 2);
    CHECK_EQ(PickOffer(offers, Kind::Road), -1);
    CHECK_EQ(PickOffer(offers, Kind::Building), -1);
    CHECK_EQ(PickOffer({}, Kind::Resource), -1);
}
