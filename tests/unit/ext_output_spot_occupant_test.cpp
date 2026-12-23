// ============================================================================
// tests/unit/ext_output_spot_occupant_test.cpp -- fix.output_spot_occupant's rule and log limit
// ============================================================================
#include "unit.h"

#include "ext/output_spot_occupant/output_spot_occupant_rule.h"

using namespace Ext::OutputSpotOccupant;

UNIT_TEST(ext_output_spot_occupant_off_is_retail) {
    CHECK(!Skip(false, true));
    CHECK(!Skip(false, false));   // retail's read runs, and faults
}

UNIT_TEST(ext_output_spot_occupant_on_skips_only_what_offers_no_work) {
    CHECK(!Skip(true, true));
    CHECK(Skip(true, false));
}

UNIT_TEST(ext_output_spot_occupant_logs_each_cell_once_up_to_the_cap) {
    LogLimit limit;
    CHECK(limit.Take(100));
    CHECK(!limit.Take(100));
    for (int i = 1; i < LogLimit::kMaxLines; ++i) CHECK(limit.Take(100 + i));
    CHECK(!limit.Take(999));
    CHECK(limit.count == LogLimit::kMaxLines);
}
