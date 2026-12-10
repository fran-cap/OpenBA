#pragma once
// ============================================================================
// src/ext/calendar_names/calendar_names_ui.h -- ext.calendar_names: what the two seams read
// ============================================================================
// NOT RETAIL. docs/extensions/handins/CALENDARNAMES.md. The two seams (StatusBarUI::OnUpdate's month text and
// EventLog::SeasonString) ask here first. Each returns false, and the seam goes on with the game's own text,
// when the row is off, the calendar is "Game / mods default" (the row off), our string table did not load, or
// the name is not in it. The rules (month index, name index) are calendar_names.h's.
// ============================================================================

#include <cstdint>

namespace UI { class String; }
namespace System { class String; }

namespace Ext {
namespace CalendarNames {

// The month's name as a UI string of our table, for TextElement::SetText (which takes a table and a key).
bool StatusText(int32_t month, UI::String* out);

// The month's name as text, for EventLog::SeasonString.
bool SeasonText(int32_t month, System::String* out);

}  // namespace CalendarNames
}  // namespace Ext
