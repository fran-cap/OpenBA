// ============================================================================
// tests/unit/ext_load_towns_test.cpp -- ext.load_towns: the rules in src/ext/load_towns/load_towns.h
// ============================================================================
#include <vector>

#include "unit.h"
#include "ext/load_towns/load_towns.h"

using namespace Ext::LoadTowns;

UNIT_TEST(ext_load_towns_builds_towns_in_first_seen_order) {
    // saves newest first: town 5, town 2, town 5, town 2, town 7
    const std::vector<int> g{5, 2, 5, 2, 7};
    const std::vector<Town> t = BuildTowns(g);
    CHECK(t.size() == 3);
    CHECK(t[0].group == 5 && t[0].count == 2 && t[0].firstSave == 0);
    CHECK(t[1].group == 2 && t[1].count == 2 && t[1].firstSave == 1);
    CHECK(t[2].group == 7 && t[2].count == 1 && t[2].firstSave == 4);
}

UNIT_TEST(ext_load_towns_skips_rows_that_are_not_saves) {
    const std::vector<int> g{-1, 3, -1, 3};
    CHECK(BuildTowns(g).size() == 1);
    CHECK(BuildTowns(g)[0].count == 2);
    CHECK(VisibleSaves(g, kAllTowns) == (std::vector<int>{1, 3}));
}

UNIT_TEST(ext_load_towns_visible_saves_by_town) {
    const std::vector<int> g{5, 2, 5, 2, 7};
    CHECK(VisibleSaves(g, 5) == (std::vector<int>{0, 2}));
    CHECK(VisibleSaves(g, 2) == (std::vector<int>{1, 3}));
    CHECK(VisibleSaves(g, 99).empty());
    CHECK(VisibleSaves(g, kAllTowns).size() == 5);
}

UNIT_TEST(ext_load_towns_resolve_filter) {
    const std::vector<int> g{5, 2, 5};
    CHECK(ResolveFilter(g, 2) == 2);
    CHECK(ResolveFilter(g, kAllTowns) == kAllTowns);
    CHECK(ResolveFilter(g, 99) == 5);                 // gone: the newest town
    CHECK(ResolveFilter({}, 3) == kAllTowns);         // no saves
    CHECK(ResolveFilter({-1, -1}, 3) == kAllTowns);
}

UNIT_TEST(ext_load_towns_keep_selection) {
    CHECK(KeepSelection({0, 2}, 2) == 2);
    CHECK(KeepSelection({0, 2}, 1) == 0);
    CHECK(KeepSelection({}, 1) == -1);
}
