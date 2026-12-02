# FARMINGINFO hand-in

`ext.farming_info`: a Farming tab in the Town Hall window. Every crop, orchard tree and livestock the game knows, in three sections, with whether the town owns it, how many fields hold it, the tiles those fields cover (the animals, for pastures), and a Go button on each row that moves the view to the next field of that kind. One class A toggle, **off by default** (it adds a tab to the Town Hall window, as the Storage tab does), no serialized state, no lock, live.

**Status (2026-12-01): written, built (perf flavour, scan PC), unit-run (2619 tests, 0 failures) and looked at in a game (2026-12-01).** Based on `main` fc7570561. The rules are covered by `tests/unit/ext_farming_info_test.cpp`; everything that touches the game was written from reading the headers and the Storage tab's code, and has never been compiled.

## 1. What it does

The tab is added after the game's own tabs (and after the Storage tab when that is on), by `UI::TabElement::AddTab`, the way `ext.storage_metrics` adds its tab. A page with a title, a framed box, column headers and a scrolling one-column table:

- **Sections** Crops, Orchards and Pastures (the game's own `SelectDescription` groups 0, 1 and 2), each with a header row "N of M owned". A section with no types is left out.
- **A row per farm type:** its icon and name (set from the type's `SelectDescription`, as the Town Hall's Agriculture tab sets its labels), **Owned** (Yes or -: the type is in `CitizenBehavior::availableFarmTypes`, the list the Crop, Orchard and Pasture boxes offer and the Agriculture tab greys by), **In use** (how many fields are set to it), **Tiles / Animals** (the cells of its crop fields or the slots of its orchards; for livestock, the animals in its pastures) and a **Go** button.
- **Go** moves the view to the next field of that kind (`PlayerToolManager::CenterOnEntity`, the call the Professions tab's go-to button makes), cycling through the fields and starting over after the last. A kind with no field does nothing.
- The types are every `ComponentDescription` with a `SelectDescription`, in the factory's order (the Agriculture tab's), so a mod's extra crops, trees and animals list themselves, with their own names and icons.
- Refreshed every 30 frames while the tab is showing; the rows are rebuilt only when the list of types changes.

## 2. Source

| file | what |
|---|---|
| `src/ext/farming_info/farming_info.h` | the rules: the tally, the third column, the number format, the header line, the go-to cycle (no engine types; unit tested) |
| `src/ext/farming_info/farming_info_town.{h,cpp}` | the game side: the farm types, the town's fields (workplace tree for crop fields and orchards, the town's pasture list for pastures) |
| `src/ext/farming_info/farming_info_tab.{h,cpp}` | the tab: add, refresh, Go button, the saved-tab note |
| `src/ext/ui/Dialog/FarmingInfoTab.rsc`, `ExtensionsStringTable.rsc` (`Farming*` keys) | the page, built on `StorageMetricsTab.rsc`; the tab button is the Town Hall's own Agri button with our caption |

## 3. Seams (`src/game/Dialog/townhallui.cpp`, each a no-op while the row is off)

| place | call |
|---|---|
| `OnCreated`, after the game's tabs and the Storage tab | `TownHallCreated` |
| `OnSerializeSettings` | `SavedTab` (the window records the tab as a tab retail has) |
| `OnUpdate` | `TownHallUpdate` |
| `OnElementEvent`, `Activated`, first | `Button` (element ids from 0x30000) |
| `~TownHallUI` | `TownHallClosed` |

## 4. Not done, not known

- **Not built or run.** Likely first-build fixes: the `ProfessionBucket` and `LabelElement::SetText` spellings (copied from `townhallui.cpp`), `ExternalFactory::FindNext`'s signature, and the `.rsc` bases (`TownHall.rsc:buttonAgri`, `labelAgri`, `inventoryTitle`, `storageHeader`, `containerBorder`).
- **Whether every field is in the workplace tree.** Crop fields and orchards are found by walking the town's workplaces by profession (each entity once), as the Workers needed code and the Professions tab do. That crop fields and orchards are listed there for every profession that works them was not checked; if some are not, the numbers are low. The fallback is a walk of the world's entities.
- **The match between a field and a type** compares the field's crop, tree or livestock template pointer to the template in the type list. They are the same objects when the Crop, Orchard and Pasture boxes set them (they offer `availableFarmTypes`); a field loaded from a save sets the pointer by name, which was not checked to resolve to the same object.
- **Pasture area** is not shown (no tile count was found); the animals are.
- **Not in this first version:** the screenshot's search box, a "Last year / This year" production table (not in the original game; a later addition, see below), and the Crop Field window's extra lines.
- **Window width:** the page is about 480 wide, inside the tab frame; the strip-width floor is copied from the Storage tab.

## 5. Later possibilities (not part of this hand-in)

- Search box over the list.
- Last year and this year's production per crop. Not in the original game. The saved history keeps 21 fixed categories (not each crop), so an exact per-crop figure needs a new saved counter (class C) or must stay at the category level.
- A Ledger that holds this tab beside Resources, Production and Graphs.

## 6. Credit

The idea of a farming list with a go-to button is seen in the closed-source Banished UX mod (UI designed by Lucio Arseni). None of that mod's code, strings or art was used.

## Changes after the first look in a game (2026-12-01)

- **The name and sprite column was missing:** `labelFarmingName` used `LabelPosition TextRight`, which the `.rsc` reader did not know (only `TextBottom`), so the label did not load. `src/ext/resources/text_enums.cpp` now has `TextLeft` 0, `TextRight` 1, `TextTop` 2 (from `LabelElement::Draw`'s modes).
- **Sprites:** a crop shows its harvested item's sprite (`NaturalResourceDescription::_building`, the `_rawMaterial`, then its `RawMaterialDescription` sprite sheet and `_name`); an orchard tree the fruit's (`FruitDescription::_rawMaterial`; the tree's NaturalResource always gives Wood); a pasture animal the sprite named by the select's `_stringName` ("Cows"), or that name without its trailing "s" ("Goats" -> "Goat", a mod's sheet names it singular), with a small override table for MegaMod's Red Friesians (`MilkyCows` -> `MilkyCowsSmall`; the 32 pixel ones are gray copies). Each falls back to the select sprite, with a `[FarmingInfo] no sprite` log line. All are drawn 20 x 20 (the retail "Cows" sprite is 16 pixels, the others 32).
- **Columns:** In use, **Tiles** (crop: the cells; orchard and pasture: the plot, width x height, from the `MapComponent` footprint) and **Count** (crop: the plants; orchard: the trees; pasture: the animals). Header tool tips (`_toolTipDialog = "ToolTip.rsc"` is needed besides the text).
- **"Only types in my town" check box** (on the title line, right): lists the owned types and any in use. **Fold buttons** (`-` / `+`) on the section headers. Both are kept for the session only.
- **It replaces the game's Trade Items tab** (`TownHall.rsc` agriTab, "Acquired Seeds and Livestock", a subset of this tab): the button is hidden (the tab bar skips a hidden button), and a window recorded on it opens on this tab. With the row off, the game's tab is as it was.
