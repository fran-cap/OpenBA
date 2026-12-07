// ============================================================================
// tests/unit/ext_pile_single_group_test.cpp -- fix.pile_single_group's rule
// ============================================================================
// src/ext/pile_single_group/pile_single_group.h without the world (docs/retail_bugs.md §38).
// ============================================================================
#include "unit.h"

#include "ext/pile_single_group/pile_single_group.h"

using Ext::PileSingleGroup::GroupIndex;

UNIT_TEST(ext_pile_single_group_row_off_is_retails_read) {
    // retail reads group [1] whatever the model's group count
    CHECK(GroupIndex(0, false) == 1);
    CHECK(GroupIndex(1, false) == 1);
    CHECK(GroupIndex(2, false) == 1);
    CHECK(GroupIndex(4, false) == 1);
}

UNIT_TEST(ext_pile_single_group_row_on_keeps_the_pile_group) {
    CHECK(GroupIndex(2, true) == 1);
    CHECK(GroupIndex(4, true) == 1);
}

UNIT_TEST(ext_pile_single_group_row_on_shows_the_items_own_mesh) {
    CHECK(GroupIndex(1, true) == 0);
}

UNIT_TEST(ext_pile_single_group_row_on_has_nothing_to_show_for_no_group) {
    CHECK(GroupIndex(0, true) < 0);
    CHECK(GroupIndex(-1, true) < 0);
}
