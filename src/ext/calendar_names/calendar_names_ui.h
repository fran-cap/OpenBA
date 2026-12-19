#pragma once
// ============================================================================
// src/ext/calendar_names/calendar_names_ui.h -- ext.calendar_names: what the seams read
// ============================================================================
// NOT RETAIL. docs/extensions/handins/CALENDARNAMES.md. The four seams (the month text of
// StatusBarUI::OnUpdateLayout and of the Town Hall's Overview tab, EventLog::SeasonString and the Family
// Tree's MonthName) call these with the game's own text already in *out. Each returns false and leaves *out
// as it was when the row is off, our string table did not load, or the name is not in it.
// The rules (name index) are calendar_names.h's.
// ============================================================================

#include <cstdint>

namespace UI { class String; }
namespace System { class String; }

namespace Ext {
namespace CalendarNames {

// The month's name as a UI string of our table (SetText takes a table and a key), written into *out.
bool StatusText(int32_t month, UI::String* out);

// The month's name as text, for EventLog::SeasonString.
bool SeasonText(int32_t month, System::String* out);

}  // namespace CalendarNames
}  // namespace Ext
