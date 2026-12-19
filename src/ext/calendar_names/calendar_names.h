#pragma once
// ============================================================================
// src/ext/calendar_names/calendar_names.h -- ext.calendar_names: the pure rules (no engine types)
// ============================================================================
// NOT RETAIL. docs/extensions/handins/CALENDARNAMES.md. The status bar shows the current month as a season
// word ("Early Spring") and the Event Log writes the same word into its lines; both read one of twelve
// strings by a month index. With the row on, the Calendar drop-down on the Enhanced tab picks one of three
// calendars of our own (seasons, northern months or southern months); this is display only. These rules need
// no engine types: where a name sits in our 36-name table, and the drop-down's item mapping. (There are no
// southern seasons: the season words follow the weather on the map, which is the same list everywhere.)
// ============================================================================

#include <cstdint>

namespace Ext {
namespace CalendarNames {

constexpr int32_t kMonths = 12;
// 1 seasons, 2 months (northern), 3 months (southern).
constexpr int32_t kCalendars = 3;

// Where the name of `month` (0..11) in `calendar` (1..3) sits in Dialog/CalendarNames.rsc:resource (key
// "Name<index>"); -1 for calendar 0 ("Game / mods default": no name of ours) or anything out of range.
inline int32_t NameIndex(int32_t calendar, int32_t month) {
    if (calendar < 1 || calendar > kCalendars || month < 0 || month >= kMonths) return -1;
    return (calendar - 1) * kMonths + month;
}

// The Enhanced tab's "Calendar" combo: item 0 is "Game / mods default" = the row off; items 1..3 are the
// row on with calendar_names_mode 1..3. The mode is kept while the row is off, so Off and back restores it.
inline int32_t ModeOf(int32_t item) { return item < 1 ? 1 : (item > kCalendars ? kCalendars : item); }
inline bool    OnOf(int32_t item) { return item >= 1; }
inline int32_t ItemOf(bool on, int32_t mode) { return on ? ModeOf(mode) : 0; }

}  // namespace CalendarNames
}  // namespace Ext
