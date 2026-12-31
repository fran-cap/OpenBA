# BUILDINGHINTS hand-in

`ext.building_hints`, class A, off by default: a line of icons, figures and words in every building's hint. The hint says what a building is for and what it costs, but not how many jobs it has or how many students it takes.

## 1. What it does
* **The line**, under the description, in as many rows as it needs. Only what a building has:
  * the job's icon and figures only: "1", "12, max 25" (built with 12, the player can raise it to 25), "up to 4, max 6" where the places grow with the field. The name is left to the icon: its plural would have to be right in every language and for every mod;
  * a person: "5 people", "5 families of 5", "20 students", "30 patients", "200 visitors";
  * a pile: "holds 6000", "holds 250 per tile", by weight, for homes, stores, markets and trading posts;
  * the circle of the tools: "radius 30", where the building works in its circle or serves the homes in it (fishing, forester, gatherer, herbalist, hunter, market); "happiness radius 35", where homes in it are happier for it (chapel, well, tavern and so on; `CitizenComponent::UpdateHappiness` adds the kinds 0 to 4 and takes kind 5 off). A mine's or a quarry's, which makes homes less happy, is not shown;
  * the product: "2000 loads in total" for a mine or a quarry. A load is `_lowCreateCount` or `_highCreateCount` pieces, by the worker's education: one or two of iron. A mine that gives two goods has the pile for them;
  * firewood: "a third less firewood than a wooden house". Only for a house of as many families as that one, since a building burns one fuel at a time for all of them (`ResidenceComponent::HeatTick`), and not for a tent: it is heated on warmer days too.

  Numbers are written as the costs in the same hint are, without a mark for the thousands.
* **The work** to build it stands behind the costs. Where the costs are "per unit of length", the work is too.

The hint opens from the toolbar and from the upgrade button of a house. The bar of a building in hand has no description and stays as it is.

**What it does not say:** what a workshop makes in a year. That depends on the worker, the way to the stores and the tools.

## 2. How
`BuildRequirementUI::OnCreated` has the building's template. The seam hands it to `BuildingHints::Opened`, which reads the numbers from the template's own descriptions each time, so a mod's changes to the game's buildings show too.

The words are `BuildingHint...` texts of `Dialog/ExtensionsStringTable.rsc`, with `@0` and `@1` for the numbers. A profession whose places are not for "visitors" has a text of its own there, by the name of its resource (`BuildingHintPlaces_teacher`), so a mod's profession is one more line of the table.

A column takes the place of the element `textToolTip` in the window's layout, with the description and the rows in it. What the layout hangs under the description, the costs, then hangs under the column. The work takes the layout's slot of "per unit of length", which moves to the end. No window of the game is replaced, so a mod's own hint window works when it keeps the names.

The row is live: a hint is made when it opens. It is off by default because it makes every hint taller.

## 3. Files and seams
| place | role |
|---|---|
| `src/ext/building_hints/hint_text.h/.cpp` | from numbers to the parts of the line, the rows (pure, `tests/unit/ext_building_hints_test.cpp`) |
| `src/ext/building_hints/building_hints.h/.cpp` | the template, the window |
| `src/ext/ui/Dialog/BuildingHint.rsc` | the line's elements |
| `tools/ext_icons/buildinghints.py` | the row's icon |

Seam: `buildrequirementui.cpp` (`OnCreated`). Row off: it tests the row and returns. The icons in the line are the game's own sprites, read from the player's game. No game content is in the tree.

## 4. Looked at
In a game (Linux release build, Vulkan, scripted input, screenshots): at 2560 x 1440 and 1920 x 1080 every hint of the game's groups, the hints of a town with five building mods, the upgrade button of a house at the top edge of the screen, the bar of a building in hand; the row switched off and on again in a running town, with a group open. After the jobs became figures: the houses, the barn, the stockpile and the market.

**Not looked at:** other languages (the words are English until the table is translated); large building mods; Windows, macOS, Android and touch controls; DirectX 11 and Metal; the Windows gate and the resave check (the maintainer's).
