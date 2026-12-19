# CALENDARNAMES hand-in

`ext.calendar_names`: a "Calendar" drop-down on the Enhanced tab picks how the game names the twelve months of its year, on the status bar, in the Town Hall's Overview tab and in the Event Log: the game's own seasons ("Early Spring"), or months ("March") for the northern or the southern half of the world. It changes only words: the clock, the weather, growth and harvest do not read them. One class A toggle, **off by default**, no serialized state, no lock, live. The calendar is the per-user setting `ext.calendar_names_mode` (1 to 3) in `settings.cfg`.

**Status (2026-12-19): built and unit-run (2655 tests, 0 failures, on `main` eb2e0b2a8). Played on Windows (DX11, debug build): the drop-down changes the status bar, the Town Hall, the Event Log and the Family Tree live, and Game / mods default brings the game's words back.** The rules, the 36 names and the registry rows are covered by `tests/unit/ext_calendar_names_test.cpp` and `ext_rsc_text_test.cpp`; the four seams and the drop-down need a running game and are checked by looking at them.

## 1. What it does

- The drop-down has four entries: **Game / mods default** (the row off: the game's own month strings, or a mod's, exactly as before), **Seasons**, **Months (northern)**, **Months (southern)**. Entries 2 to 4 turn the row on and set `ext.calendar_names_mode` to 1 to 3. The calendar is kept while the row is off, so Off and back restores it.
- Month index 0 is the start of Early Spring (the game's own index, `(int)(yearSeconds / 3600 * 12)`, 12 or more becomes 0). Northern months start at March (index 0 = March); southern ones are the same list six months on (index 0 = September). The seasons are the game's own twelve words from `Dialog/StringTable.rsc:seasons` (Early Spring, Spring, Late Spring, ..., Late Winter); "Autumn", not "Fall".
- There are no southern seasons. A season word names the weather, and the weather on the map is the same whichever half of the world the player has in mind: the start of a game is a spring thaw, which is spring in the south too. Only the month names differ.
- It is live: the status bar reads the text every update, so the new name shows on the next frame. Event Log lines already written keep the name they were made with (the game stores the season word when the event is added); new lines use the chosen calendar. The Family Tree's "Year 12, Early Spring" text asks the same function (its own `MonthName` in `toolbar_page.cpp` reads the game's table directly, so it asks ours first) and follows the choice.
- The 36 names are one string table of ours, `Dialog/CalendarNames.rsc:resource` (`Name0` to `Name35`, calendar-major; a file loaded by its name is its `resource` object), embedded in the exe like the other extension text. If it cannot be loaded, one line is logged and every place keeps the game's text.

## 2. Source

| file | what |
|---|---|
| `src/ext/calendar_names/calendar_names.h` | the name index and the combo's item mapping (no engine types; unit tested) |
| `src/ext/calendar_names/calendar_names_ui.{h,cpp}` | the reads: the name as a `UI::String` of our table (status bar, Town Hall) and as text (Event Log, Family Tree), `false` meaning "leave the game's" |
| `src/ext/calendar_names/enhanced_entry.cpp` | the Enhanced tab's "Calendar" combo |
| `src/ext/ui/Dialog/CalendarNames.rsc` | the 36 names |
| `src/ext/ui/Dialog/EnhancedOptions.rsc` | the label, the combo and its four items (the last row of the page's table) |
| `registry.*` | the row `calendar_names` and the range key `calendar_names_mode` |
| `tools/ext_icons/calendarnames.py` | the row's icon, generated |

## 3. Seams

| place | change |
|---|---|
| `src/game/Dialog/statusbarui.cpp`, `OnUpdateLayout`, the month text | before the game builds the month, `GiveBackGameTable` puts the game's table back on the element if ours is there (the game looks its key up in the element's own table, so without it the row turned off shows nothing); one call before `SetText`: `StatusText` replaces the game's `UI::String` with ours when the row is on, and leaves it alone otherwise |
| `src/game/Game/eventlog.cpp`, `EventLog::SeasonString` | one call after the table read: `SeasonText` replaces the text with ours when the row is on |
| `src/game/Dialog/townhallui.cpp`, the Overview tab's month | `GiveBackGameTable` before the game builds the month, as in the status bar; one call before `SetText`: `StatusText` replaces the month's `UI::String` with ours when the row is on, and leaves it alone otherwise |
| `src/ext/family_tree/toolbar_page.cpp`, `MonthName` | `SeasonText` first (this one reads the game's `seasons` table itself); otherwise as before |

With the row off each call returns first on `Ext().calendar_names`.

Rule 7 (no game content): the icon is drawn by `tools/ext_icons/calendarnames.py`. The twelve season words are the game's own words, typed into our table as text; no file of the game is copied.

## 4. Not done, not known

- **Looked at so far:** the drop-down, the status bar, the Town Hall's Overview tab, the Event Log and the Family Tree in a new game, and the chosen calendar still set after a save is loaded. Not looked at: a mod that renames the months with "Game / mods default", other platforms and renderers.
- **Event Log history.** Lines written before a switch keep their old word (above).
- **Other readers.** Anything else that reads the game's `seasons` table or the status bar's `Month<i>` strings directly (not through these places) is not changed; a search of `src/` found only the Family Tree's `MonthName` and the Town Hall's month text (both handled above); the disease and boat notices go through `EventLog::SeasonString`.
- **Not done:** calendars from a file the player writes, other languages, a calendar that follows the map's hemisphere.
