#pragma once
// ============================================================================
// src/ext/calendar_names/calendar_names.h -- ext.calendar_names: the pure rules (no engine types)
// ============================================================================
// NOT RETAIL. docs/extensions/handins/CALENDARNAMES.md. The status bar shows the current month as a season
// word ("Early Spring") and the Event Log writes the same word into its lines; both read one of twelve
// strings by a month index. With the row on, the Calendar drop-down on the Enhanced tab picks one of four
// calendars of our own (seasons or months, northern or southern); this is display only. These rules need no
// engine types: the month index (the game's own formula) and where a name sits in our 48-name table.
// ============================================================================

#include <cstdint>

namespace Ext {
namespace CalendarNames {

constexpr int32_t kMonths = 12;
constexpr int32_t kCalendars = 4;    // 1 seasons (northern), 2 months (northern), 3 seasons (southern), 4 months (southern)

// The month index the game uses (StatusBarUI::OnUpdate, EventLog::SeasonString): (int)(yearSeconds / 3600 * 12),
// 12 or more becomes 0. A negative, NaN or huge time is a bad clock, not a month: 0.
inline int32_t MonthFromSeconds(float yearSeconds) {
    if (!(yearSeconds >= 0.0f)) return 0;                 // negative and NaN
    const float idx = yearSeconds / 3600.0f * 12.0f;
    if (!(idx < static_cast<float>(kMonths))) return 0;   // the game's wrap, and infinity
    return static_cast<int32_t>(idx);
}

// Where the name of `month` (0..11) in `calendar` (1..4) sits in Dialog/CalendarNames.rsc:calendarNames (key
// "Name<index>"); -1 for calendar 0 ("Game / mods default": no name of ours) or anything out of range.
inline int32_t NameIndex(int32_t calendar, int32_t month) {
    if (calendar < 1 || calendar > kCalendars || month < 0 || month >= kMonths) return -1;
    return (calendar - 1) * kMonths + month;
}

// The Enhanced tab's "Calendar" combo: item 0 is "Game / mods default" = the row off; items 1..4 are the row on
// with calendar_names_mode 1..4. The mode is kept while the row is off, so Off and back restores it.
inline int32_t ModeOf(int32_t item) { return item < 1 ? 1 : (item > kCalendars ? kCalendars : item); }
inline bool    OnOf(int32_t item) { return item >= 1; }
inline int32_t ItemOf(bool on, int32_t mode) { return on ? ModeOf(mode) : 0; }

}  // namespace CalendarNames
}  // namespace Ext
