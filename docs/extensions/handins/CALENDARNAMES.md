# CALENDARNAMES hand-in

`ext.calendar_names`: a "Calendar" drop-down on the Enhanced tab picks how the game names the twelve months of its year, on the status bar, in the Town Hall's Overview tab and in the Event Log: the game's own seasons ("Early Spring"), or months ("March"), for the northern or the southern half of the world. It changes only words: the clock, the weather, growth and harvest do not read them. One class A toggle, **off by default**, no serialized state, no lock, live. The calendar is the per-user setting `ext.calendar_names_mode` (1 to 4) in `settings.cfg`.

**Status (2026-12-10): built, unit-run (2604 tests, 0 failures) and played on Windows (DX11 build): the drop-down changes the status bar, the Event Log and the Family Tree live.** Based on `main` 34684bc4d. The rules, the 48 names and the registry rows are covered by `tests/unit/ext_calendar_names_test.cpp` and `ext_rsc_text_test.cpp`; the two seams and the drop-down need a running game and are checked by looking at them.

## 1. What it does

- The drop-down has five entries: **Game / mods default** (the row off: the game's own month strings, or a mod's, exactly as before), **Seasons (northern)**, **Months (northern)**, **Seasons (southern)**, **Months (southern)**. Entries 2 to 5 turn the row on and set `ext.calendar_names_mode` to 1 to 4. The calendar is kept while the row is off, so Off and back restores it.
- Month index 0 is the start of Early Spring (the game's own index, `(int)(yearSeconds / 3600 * 12)`, 12 or more becomes 0). Northern months start at March (index 0 = March); southern ones are the same list six months on (index 0 = September), and the southern seasons likewise (index 0 = Early Autumn). The seasons are the game's own twelve words from `Dialog/StringTable.rsc:seasons` (Early Spring, Spring, Late Spring, ..., Late Winter); "Autumn", not "Fall".
- It is live: the status bar reads the text every update, so the new name shows on the next frame. Event Log lines already written keep the name they were made with (the game stores the season word when the event is added); new lines use the chosen calendar. The Family Tree's "Year 12, Early Spring" text asks the same function (its own `MonthName` in `toolbar_page.cpp` reads the game's table directly, so it asks ours first) and follows the choice.
- The 48 names are one string table of ours, `Dialog/CalendarNames.rsc:resource (a file loaded by its name is its `resource` object)` (`Name0` to `Name47`, calendar-major), embedded in the exe like the other extension text. If it cannot be loaded, one line is logged and both places keep the game's text.

## 2. Source

| file | what |
|---|---|
| `src/ext/calendar_names/calendar_names.h` | the month index, the name index and the combo's item mapping (no engine types; unit tested) |
| `src/ext/calendar_names/calendar_names_ui.{h,cpp}` | the reads: the name as a `UI::String` of our table (status bar) and as text (Event Log), `false` meaning "leave the game's" |
| `src/ext/calendar_names/enhanced_entry.cpp` | the Enhanced tab's "Calendar" combo |
| `src/ext/ui/Dialog/CalendarNames.rsc` | the 48 names |
| `src/ext/ui/Dialog/EnhancedOptions.rsc` | the label, the combo and its five items (row 22 of the page's table; the rows below moved down by one) |
| `registry.*` | the row `calendar_names` and the range key `calendar_names_mode` |
| `tools/ext_icons/calendarnames.py` | the row's icon, generated |

## 3. Seams

| place | change |
|---|---|
| `src/game/Dialog/statusbarui.cpp`, `OnUpdate`, the month text | one call before `SetText`: `StatusText` replaces the game's `UI::String` with ours when the row is on, and leaves it alone otherwise |
| `src/game/Game/eventlog.cpp`, `EventLog::SeasonString` | one call after the table read: `SeasonText` replaces the text with ours when the row is on |
| `src/game/Dialog/townhallui.cpp`, the Overview tab's month | one call before `SetText`: `StatusText` replaces the month's `UI::String` with ours when the row is on, and leaves it alone otherwise |
| `src/ext/family_tree/toolbar_page.cpp`, `MonthName` | `SeasonText` first (this one reads the game's `seasons` table itself); otherwise as before |

With the row off each call returns first on `Ext().calendar_names`.

Rule 7 (no game content): the icon is drawn by `tools/ext_icons/calendarnames.py`. The twelve season words are the game's own words, typed into our table as text; no file of the game is copied.

## 4. Not done, not known

- **Looked at so far:** the drop-down, the status bar, the Town Hall's Overview tab, the Event Log and the Family Tree in a new game, and the chosen calendar still set after a save is loaded. Not looked at: a mod that renames the months with "Game / mods default", other platforms and renderers.
- **Event Log history.** Lines written before a switch keep their old word (above).
- **Other readers.** Anything else that reads the game's `seasons` table or the status bar's `Month<i>` strings directly (not through these places) is not changed; a search of `src/` found only the Family Tree's `MonthName` and the Town Hall's month text (both handled above); the disease and boat notices go through `EventLog::SeasonString`.
- **Not done:** calendars from a file the player writes, other languages, a calendar that follows the map's hemisphere.
