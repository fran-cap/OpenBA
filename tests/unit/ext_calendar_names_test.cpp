// ============================================================================
// tests/unit/ext_calendar_names_test.cpp -- ext.calendar_names: the rules in calendar_names.h
// ============================================================================
#include "unit.h"
#include "ext/calendar_names/calendar_names.h"
#include "ext/registry.h"
#include "io/settings_file.h"

#include <cstdint>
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

UNIT_TEST(ext_calendar_names_index_maps_each_calendar) {
    CHECK(NameIndex(1, 0) == 0);
    CHECK(NameIndex(1, 11) == 11);
    CHECK(NameIndex(2, 0) == 12);
    CHECK(NameIndex(3, 5) == 29);
    CHECK(NameIndex(3, 11) == 35);
    CHECK(NameIndex(0, 3) == -1);               // 0 is "Game / mods default": no name of ours
    CHECK(NameIndex(4, 0) == -1);
    CHECK(NameIndex(-1, 0) == -1);
    CHECK(NameIndex(1, -1) == -1);
    CHECK(NameIndex(1, 12) == -1);
    CHECK(kCalendars * kMonths == 36);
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
        CHECK(mode->minValue == 1 && mode->maxValue == 3 && mode->defaultValue == 1);
        CHECK(std::string(mode->owner) == "calendar_names");
    }
}

UNIT_TEST(ext_calendar_names_mode_is_clamped) {
    CHECK(ResolveText("ext.calendar_names_mode=3\n").val.calendar_names_mode == 3);
    // a hand edit: back inside 1..3
    CHECK(ResolveText("ext.calendar_names_mode=0\n").val.calendar_names_mode >= 1);
    CHECK(ResolveText("ext.calendar_names_mode=0\n").val.calendar_names_mode <= 3);
    CHECK(ResolveText("ext.calendar_names_mode=99\n").val.calendar_names_mode == 3);
    CHECK(ResolveText("ext.calendar_names_mode=-1\n").val.calendar_names_mode >= 1);
    // not a number: the default
    CHECK(ResolveText("ext.calendar_names_mode=junk\n").val.calendar_names_mode == 1);
    CHECK(ResolveText("").val.calendar_names_mode == 1);
}

UNIT_TEST(ext_calendar_names_combo_item_mapping) {
    // the row off: "Game / mods default", whatever the kept calendar
    CHECK(ItemOf(false, 3) == 0);
    CHECK(ItemOf(true, 1) == 1 && ItemOf(true, 2) == 2 && ItemOf(true, 3) == 3);
    CHECK(ItemOf(true, 99) == 3 && ItemOf(true, 0) == 1 && ItemOf(true, -7) == 1);
    CHECK(!OnOf(0) && OnOf(1) && OnOf(3));
    CHECK(ModeOf(2) == 2 && ModeOf(3) == 3);
    // the combo's own bounds are 0..3, but never read out of range
    CHECK(ModeOf(0) == 1 && ModeOf(-1) == 1 && ModeOf(9) == 3);
}
