// ============================================================================
// tests/unit/ext_calendar_names_test.cpp -- ext.calendar_names: the rules in calendar_names.h
// ============================================================================
#include "unit.h"
#include "ext/calendar_names/calendar_names.h"
#include "ext/registry.h"
#include "io/settings_file.h"

#include <cmath>
#include <cstdint>
#include <limits>
#include <string>

using namespace Ext::CalendarNames;

namespace {

using IO::SettingsFile::Entries;

bool EntriesLookup(void* ctx, const char* key, std::string& value) {
    const Entries* entries = static_cast<const Entries*>(ctx);
    for (const IO::SettingsFile::Entry& e : *entries) {
        if (e.key == key) {
            value = e.value;
            return true;
        }
    }
    return false;
}

Ext::State ResolveText(const char* text) {
    Entries entries = IO::SettingsFile::Parse(std::string(text));
    return Ext::Resolve(&EntriesLookup, &entries, nullptr, nullptr);
}

}  // namespace

UNIT_TEST(ext_calendar_names_month_matches_the_game_formula) {
    CHECK(MonthFromSeconds(0.0f) == 0);
    CHECK(MonthFromSeconds(299.99f) == 0);
    CHECK(MonthFromSeconds(300.0f) == 1);
    CHECK(MonthFromSeconds(3599.9f) == 11);
    CHECK(MonthFromSeconds(3600.0f) == 0);      // the game's own wrap: index >= 12 becomes 0
    CHECK(MonthFromSeconds(7200.0f) == 0);
}

UNIT_TEST(ext_calendar_names_month_never_leaves_range) {
    const float bad[] = { -5.0f, -1e30f, std::numeric_limits<float>::quiet_NaN(), 1e30f,
                          std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity() };
    for (float s : bad) {
        const int32_t m = MonthFromSeconds(s);
        CHECK(m >= 0 && m < kMonths);
    }
}

UNIT_TEST(ext_calendar_names_index_maps_each_calendar) {
    CHECK(NameIndex(1, 0) == 0);
    CHECK(NameIndex(1, 11) == 11);
    CHECK(NameIndex(2, 0) == 12);
    CHECK(NameIndex(3, 5) == 29);
    CHECK(NameIndex(4, 11) == 47);
    CHECK(NameIndex(0, 3) == -1);               // 0 is "Game / mods default": no name of ours
    CHECK(NameIndex(5, 0) == -1);
    CHECK(NameIndex(-1, 0) == -1);
    CHECK(NameIndex(1, -1) == -1);
    CHECK(NameIndex(1, 12) == -1);
    CHECK(kCalendars * kMonths == 48);
}

UNIT_TEST(ext_calendar_names_row_is_class_a_default_off) {
    const Ext::Entry* row = Ext::FindEntry("calendar_names");
    CHECK(row != nullptr);
    if (row == nullptr) return;
    CHECK(row->cls == Ext::Class::A);
    CHECK(!row->defaultOn);   // the player's call: it changes words the player has not asked to change
    const Ext::ValueKey* mode = Ext::FindValueKey("calendar_names_mode");
    CHECK(mode != nullptr);
    if (mode != nullptr) {
        CHECK(mode->minValue == 1 && mode->maxValue == 4 && mode->defaultValue == 1);
        CHECK(std::string(mode->owner) == "calendar_names");
    }
}

UNIT_TEST(ext_calendar_names_mode_is_clamped) {
    CHECK(ResolveText("ext.calendar_names_mode=3\n").val.calendar_names_mode == 3);
    CHECK(ResolveText("ext.calendar_names_mode=0\n").val.calendar_names_mode >= 1);     // a hand edit: back inside 1..4
    CHECK(ResolveText("ext.calendar_names_mode=0\n").val.calendar_names_mode <= 4);
    CHECK(ResolveText("ext.calendar_names_mode=99\n").val.calendar_names_mode == 4);
    CHECK(ResolveText("ext.calendar_names_mode=-1\n").val.calendar_names_mode >= 1);
    CHECK(ResolveText("ext.calendar_names_mode=junk\n").val.calendar_names_mode == 1);  // not a number: the default
    CHECK(ResolveText("").val.calendar_names_mode == 1);
}

UNIT_TEST(ext_calendar_names_combo_item_mapping) {
    CHECK(ItemOf(false, 3) == 0);                  // the row off: "Game / mods default", whatever the kept calendar
    CHECK(ItemOf(true, 1) == 1 && ItemOf(true, 3) == 3 && ItemOf(true, 4) == 4);
    CHECK(ItemOf(true, 99) == 4 && ItemOf(true, 0) == 1 && ItemOf(true, -7) == 1);
    CHECK(!OnOf(0) && OnOf(1) && OnOf(4));
    CHECK(ModeOf(2) == 2 && ModeOf(4) == 4);
    CHECK(ModeOf(0) == 1 && ModeOf(-1) == 1 && ModeOf(9) == 4);   // the combo's own bounds are 0..4, but never read out of range
}
