// ============================================================================
// tests/unit/ext_farming_info_test.cpp -- ext.farming_info: the rules in src/ext/farming_info/farming_info.h
// ============================================================================
#include "unit.h"
#include "ext/farming_info/farming_info.h"

using namespace Ext::FarmingInfo;

UNIT_TEST(ext_farming_info_adds_fields) {
    Tally t;
    AddField(t, 120, 120);
    AddField(t, 120, 120);
    AddField(t, -1, -1);        // a field not set up: counted, adds nothing
    CHECK(t.inUse == 3);
    CHECK(t.area == 240);
    CHECK(t.items == 240);
}

UNIT_TEST(ext_farming_info_tiles_and_items_are_separate) {
    Tally orchard;                // a 6 x 6 orchard with a tree to every other square: 36 tiles, 9 trees
    AddField(orchard, 36, 9);
    AddField(orchard, 20, 6);
    CHECK(orchard.area == 56);
    CHECK(orchard.items == 15);
    Tally pasture;                // pastures: the plot and the animals on it
    AddField(pasture, 64, 12);
    AddField(pasture, 100, 7);
    CHECK(pasture.inUse == 2);
    CHECK(pasture.area == 164);
    CHECK(pasture.items == 19);
}

UNIT_TEST(ext_farming_info_number_format) {
    CHECK(Grouped(0) == "0");
    CHECK(Grouped(999) == "999");
    CHECK(Grouped(1680) == "1,680");
    CHECK(Grouped(2880000) == "2,880,000");
    CHECK(Grouped(-1200) == "-1,200");
    CHECK(OwnedLine(8, 8) == "8 of 8 owned");
}

UNIT_TEST(ext_farming_info_next_field_cycles) {
    CHECK(NextField(-1, 0) == -1);
    CHECK(NextField(-1, 3) == 0);
    CHECK(NextField(0, 3) == 1);
    CHECK(NextField(2, 3) == 0);   // wraps
    CHECK(NextField(7, 3) == 0);   // a stale index starts over
    CHECK(NextField(0, 1) == 0);
}

UNIT_TEST(ext_farming_info_valid_category) {
    CHECK(ValidCategory(kCrop) && ValidCategory(kPasture));
    CHECK(!ValidCategory(-1) && !ValidCategory(3));
}
