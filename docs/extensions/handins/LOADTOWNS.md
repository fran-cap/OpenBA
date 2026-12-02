# LOADTOWNS hand-in

`ext.load_towns`: the Load screen gets a list of towns on its left, and the table of save thumbnails on its right shows only the saves of the chosen town. One class A toggle, on by default, no serialized state, no save touched, the Save screen unchanged; takes effect the next time the Load screen opens.

**Status (2026-12-01): written, built (perf flavour, scan PC), unit-run (2619 tests, 0 failures) and looked at in a game (2026-12-01).** Based on `main` fc7570561. The rules are covered by `tests/unit/ext_load_towns_test.cpp`; the dialog side was written from `saveloaddialog.cpp` and the vanilla `Dialog/SaveLoad.rsc` and has never been compiled.

## 1. What it does

A town is the set of saves with an equal description, the name the game already shows under each thumbnail. On the Load screen (mode 1 only):

- A column on the left has one button per town, with the number of saves, and **All saves** at the top. The towns are in the order of their newest save (the list is newest first). The chosen button is drawn at full strength, the others dimmed.
- The Load screen opens on the town of the newest save. Choosing a town fills the table with its saves only, selects its newest save, and keeps Load, Delete and the thumbnail selection working on the same save indexes as before.
- After a delete the list is re-read; the chosen town stays if it still has saves, else the newest town is shown.

## 2. How

`Dialog/LoadTowns.rsc` holds `pageSelectTowns`: a horizontal ribbon of the town column (a scrolling one-column table, `tableLoadTowns`) and a copy of the game's scrolling table of saves (`tableLoadSaves`, same size). `load_towns_dialog.cpp` adds it as one more page of the dialog's `mainPage`, points `tableSaveList` at the new table, and makes page 2 the page shown when idle. `PopulateFileList` then fills the new table as it filled the old, but over the saves shown: row `i` is save `SaveAt(i)`, and a thumbnail's element id is the save index plus 4 as before, so selection, `DoLoad` and `DoDelete` are untouched. The grouping, the filter and the selection rule are in `load_towns.h` (no engine types).

## 3. Seams (`src/game/Dialog/saveloaddialog.cpp`)

| place | change |
|---|---|
| `OnOpened` | `Opened`: build the page, point `tableSaveList` at it |
| `PopulateFileList` | `Refresh` first; the row count is `ShownCount`; row `i` reads `SaveAt(i)`; the thumbnail id is the save index + 4 |
| `OnUpdateLayout` | the active page is `SelectPage` (1 or 2); the selection marks loop over the rows shown |
| `OnElementEvent` | a town button (ids from 100000) sets the filter and calls `PopulateFileList` |

With the row off, or in the Save screen, or when the resource does not load, each call returns the game's own value (page 1, every save, identity row to save).

## 4. Not done, not known

- **Not built or run.** Likely first-build fixes: the `PageElement::AddChild` call (assumed to add a page), `Element::SetColor` on a button, and whether `SetSize` on the town table behaves as the saves table's does.
- **The dialog's width:** the page is about 740 wide against the game's 572 minimum; whether the dialog grows to fit, and how it looks at the phone-menu scale, is not known.
- **Names are exact:** two saves of a town renamed apart (a space, a case) are two towns. A name the game can show empty is listed as "(no name)".
- **Thumbnail cost:** choosing a town rebuilds the thumbnails of its saves (the game's own routine), so a town with very many saves takes a moment.
- Saves from a town the player renamed in game keep the name they were saved under.

## 5. Credit

The idea of towns in the Load screen is seen in the closed-source Banished UX mod (UI designed by Lucio Arseni). None of that mod's code, strings or art was used.

## Changes after the first look in a game (2026-12-01)

- The first version based the town button on `SharedElements.rsc:borderButton`, which is not in the game's packages (they hold only reached objects), so the page did not build and the Load screen stayed as the game's. It is based on `buttonApply` now. The chosen town is marked with `>` before its name and its text drawn white (a button's own color is reset by its state); the buttons fill the column.
