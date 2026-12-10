// src/ext/calendar_names/enhanced_entry.cpp -- ext.calendar_names' row of the Enhanced tab (CALENDARNAMES)
//
// NOT RETAIL. The combo "Calendar": Game / mods default, Seasons (northern), Months (northern), Seasons
// (southern), Months (southern). "Game / mods default" is the bool row `ext.calendar_names` off; the other four turn it
// on and set the valued key `ext.calendar_names_mode` 1..4. Live: the status bar shows the new name on the next
// frame (docs/extensions/handins/CALENDARNAMES.md).

#include "ext/calendar_names/calendar_names.h"
#include "ext/enhanced_tab/enhanced_tab.h"
#include "ext/registry.h"

#include "ui/ComboElement.h"

#include <cstdio>

namespace Ext {
namespace EnhancedTab {

namespace {

UI::ComboElement* g_combo = nullptr;

void Open(UI::Element* page) {
    g_combo = FindElement<UI::ComboElement>(page, "comboCalendarNames");
    const Entry* row = FindEntry("calendar_names");
    const int item = row != nullptr ? CalendarNames::ItemOf(Requested(*row), Val().calendar_names_mode) : 0;
    if (g_combo != nullptr) g_combo->SetCurrentItem(item);
    std::fprintf(stderr, "[CalendarNames] combo=%p item=%d\n", static_cast<void*>(g_combo), item);
}

void Apply() {
    if (g_combo == nullptr) return;
    const Entry* row = FindEntry("calendar_names");
    if (row == nullptr) return;
    const int item = g_combo->_currentItem;
    const bool on = CalendarNames::OnOf(item);
    if (on != Requested(*row)) SetAndRecord(*row, on);
    // The calendar is kept while the row is off, so Off and back restores it.
    if (on) {
        const int mode = CalendarNames::ModeOf(item);
        const ValueKey* key = FindValueKey("calendar_names_mode");
        if (key != nullptr && Val().calendar_names_mode != mode) SetValueAndRecord(*key, mode);
    }
    std::fprintf(stderr, "[CalendarNames] Apply: item=%d requested=%d mode=%d\n", item, Requested(*row) ? 1 : 0,
                 Val().calendar_names_mode);
}

void Close() { g_combo = nullptr; }

}  // namespace

const Contribution& CalendarNamesEntry() {
    static const Contribution c = { "calendar_names", Open, Apply, Close, nullptr };
    return c;
}

}  // namespace EnhancedTab
}  // namespace Ext
