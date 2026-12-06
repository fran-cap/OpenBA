# FARMINGINFO hand-in

`ext.farming_info`: a Farming tab in the Town Hall window, in place of the game's Trade Items tab. Every crop, orchard tree and livestock the game knows, in three sections, with whether the town owns it, how many fields hold it, the squares those fields cover, what stands on them (plants, trees or animals), and a Go button on each row that moves the view to the next field of that kind. One class A toggle, **off by default** (it adds a tab to the Town Hall window and hides another, as the Storage tab adds one), no serialized state, no lock, live.

**Status: built (perf flavour), unit-run and looked at in a game.** Based on `main` fc7570561. The rules are covered by `tests/unit/ext_farming_info_test.cpp`; the parts that touch the game (`farming_info_town.cpp`, `farming_info_tab.cpp`, `Dialog/FarmingInfoTab.rsc`) need a live Town Hall window and are checked by looking at it.

## 1. What it does

The tab is added after the game's own tabs (and after the Storage tab when that is on), by `UI::TabElement::AddTab`, the way `ext.storage_metrics` adds its tab. A page with a title, a check box, a framed box, column headers and a scrolling one-column table:

- **Sections** Crops, Orchards and Pastures (the game's own `SelectDescription` groups 0, 1 and 2). A header row has a fold button (`-` / `+`, the section's types are listed or not), the section's name and, under the Owned column, "owned / all" ("1 / 64"; its tool tip says what the two numbers are). A section with no types is left out.
- **A row per farm type**, under the headers **Resource**, **Owned**, **In use**, **Tiles** and **Count**: its icon and name (set from the type's `SelectDescription`, as the Town Hall's Agriculture tab sets its labels); **Owned** (Yes or -: the type is in `CitizenBehavior::availableFarmTypes`, the list the Crop, Orchard and Pasture boxes offer and the Agriculture tab greys by); **In use** (how many fields are set to it); **Tiles** (the squares of its fields: a crop field's cells, an orchard's or pasture's plot, width x height, from the `MapComponent` footprint); **Count** (what stands on them: a crop field's planted slots, an orchard's planted trees, a pasture's animals); and a **Go** button (the game's own `ArrowRight` sprite). Every column header but the first has a tool tip.
- **Go** moves the view to the next field of that kind (`PlayerToolManager::CenterOnEntity`, the call the Professions tab's go-to button makes), cycling through the fields and starting over after the last. A kind with no field does nothing.
- **"Only types in my town"** (a check box on the title line) lists the owned types and any in use. The check box and the folds are kept for the session only.
- The types are every `ComponentDescription` with a `SelectDescription`, in the factory's order (the Agriculture tab's), so a mod's extra crops, trees and animals list themselves, with their own names and icons. The list is made once when the window is created; a refresh (every 30 frames while the tab is showing) only counts what the town has, and the rows are rebuilt only when the shape of the list changes.
- **It replaces the game's Trade Items tab** (`TownHall.rsc` agriTab, "Acquired Seeds and Livestock", a subset of this tab): the tab's button is hidden (the tab bar skips a hidden button), and a window recorded on it opens on this tab. With the row off, the game's tab is as it was.
- **Sprites:** a crop shows its harvested item's sprite (`NaturalResourceDescription::_building`, the `_rawMaterial`, then its `RawMaterialDescription` sprite sheet and `_name`); an orchard tree the fruit's (`FruitDescription::_rawMaterial`; the tree's NaturalResource always gives Wood); a pasture animal the sprite named by the select's `_stringName` ("Cows"), or that name without its trailing "s" ("Goats" -> "Goat", a mod's sheet names it singular). An animal whose own sprite is a gray copy of its icon has the colored one named in `ExtensionsStringTable.rsc` under `FarmingSprite_<_stringName>` (MegaMod's Red Friesians: `FarmingSprite_MilkyCows` = `MilkyCowsSmall`); another mod's animal is one more line there. Each falls back to the select sprite, with one `[FarmingInfo] no sprite` log line per type. All are drawn 20 x 20 (the retail "Cows" sprite is 16 pixels, the others 32).

## 2. Source

| file | what |
|---|---|
| `src/ext/farming_info/farming_info.h` | the rules: the tally, the number format, the go-to cycle (no engine types; unit tested) |
| `src/ext/farming_info/farming_info_town.{h,cpp}` | the game side: the farm types (`ListTypes`, once per window), the town's fields counted in (`Count`; workplace tree for crop fields and orchards, the town's pasture list for pastures) |
| `src/ext/farming_info/farming_info_tab.{h,cpp}` | the tab: add, refresh, Go button, the saved-tab note |
| `src/ext/ui/Dialog/FarmingInfoTab.rsc`, `ExtensionsStringTable.rsc` (`Farming*` keys) | the page, built on `StorageMetricsTab.rsc`; the tab button is the Town Hall's own Agri button with our caption |
| `src/engine/ui/TabElement.h` | `GetTabButton` / `GetTabPage`: a tab's button and page, so the tab that is hidden is found without repeating the child index rule |

## 3. Seams (`src/game/Dialog/townhallui.cpp`, each a no-op while the row is off)

| place | call |
|---|---|
| `OnCreated`, after the game's tabs and the Storage tab | `TownHallCreated` |
| `OnSerializeSettings` | `SavedTab` (the window records the tab as a tab retail has) |
| `OnUpdate` | `TownHallUpdate` |
| `OnElementEvent`, `Activated`, first | `Button` (element ids from 0x30000) |
| `~TownHallUI` | `TownHallClosed` |

With the Storage tab also on, a window closed on Storage reopens on Farming (see #353).

## 4. Not known

- **Whether every field is in the workplace tree.** Crop fields and orchards are found by walking the town's workplaces by profession (each entity once), as the Workers needed code and the Professions tab do. That crop fields and orchards are listed there for every profession that works them was not checked; if some are not, the numbers are low. The fallback is a walk of the world's entities.
- **The match between a field and a type** compares the field's crop, tree or livestock template pointer to the template in the type list. They are the same objects when the Crop, Orchard and Pasture boxes set them (they offer `availableFarmTypes`); a field loaded from a save sets the pointer by name, which was not checked to resolve to the same object.
- **The fold button rebuilds the table from inside its own `Activated` event.** Read from the code, not run under a debugger: the button only queues the event (`ButtonElement::Update`), so none of its methods is on the stack when the handler runs; `UserInterface::UpdateEvents` copies the record, passes the element as a plain pointer (`InternalPtr` does not count references) and does not touch it after the call; `TownHallUI::OnElementEvent` ignores that argument; the interface keeps no hovered or focused element pointer. The fold button has a tool tip, and a showing tip keeps its element as `_dataSource`, which is only compared and loaded, never dereferenced (`element_vtable.cpp`, `userinterface_frame.cpp`); the next tip closes the old one. It was used in a game without trouble.
- **Not in this version:** a search box, a "Last year / This year" production table (not in the original game), and the Crop Field window's extra lines.

## 5. Later possibilities (not part of this hand-in)

- Search box over the list.
- Last year and this year's production per crop. Not in the original game. The saved history keeps 21 fixed categories (not each crop), so an exact per-crop figure needs a new saved counter (class C) or must stay at the category level.
- A Ledger that holds this tab beside Resources, Production and Graphs.

## 6. Credit

The idea of a farming list with a go-to button is seen in the closed-source Banished UX mod (UI designed by Lucio Arseni). None of that mod's code, strings or art was used.
