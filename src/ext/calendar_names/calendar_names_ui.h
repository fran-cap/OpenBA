#pragma once
// ============================================================================
// src/ext/calendar_names/calendar_names_ui.h -- ext.calendar_names: what the seams read
// ============================================================================
// NOT RETAIL. docs/extensions/handins/CALENDARNAMES.md. The four seams (the month text of
// StatusBarUI::OnUpdateLayout and of the Town Hall's Overview tab, EventLog::SeasonString and the Family
// Tree's MonthName) call these with the game's own text already in *out. Each returns false and leaves *out
// as it was when the row is off, our string table did not load, or the name is not in it.
// The status bar and the Town Hall build the month from the table their text element already holds, and
// once StatusText has run that table is ours. So those two seams call GiveBackGameTable on the element's
// text before the game builds the month: without it, turning the row off would look the game's key up in
// our table and show nothing.
// The rules (name index) are calendar_names.h's.
// ============================================================================

#include <cstdint>

namespace UI { class String; }
namespace System { class String; }

namespace Ext {
namespace CalendarNames {

// The two text elements whose table the game reads back.
enum class Shown { StatusBar, TownHall, Count };

// *shown is the element's current text. Holding the game's table: it is remembered for `which`. Holding
// ours: the remembered game table is put back, so the game's next lookup finds its own key.
void GiveBackGameTable(Shown which, UI::String* shown);

// The month's name as a UI string of our table (SetText takes a table and a key), written into *out.
bool StatusText(int32_t month, UI::String* out);

// The month's name as text, for EventLog::SeasonString.
bool SeasonText(int32_t month, System::String* out);

}  // namespace CalendarNames
}  // namespace Ext
