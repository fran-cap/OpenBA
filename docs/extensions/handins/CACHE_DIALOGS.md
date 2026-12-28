# CACHE_DIALOGS -- the open windows' per-frame walks

Faithful perf work: the same results by proof, unconditional, no toggle. Every item costs only while its window is
open (town status, professions, town hall) or its tool is dragged (removal), once per rendered frame.

**No game run was done.** The numbers are models of the loops under Cachegrind and a clock, not the game, and the
COMPPROF=4 shadows named below have not been run. The stress run opens none of these windows, so it neither times
them nor reaches the shadows: open the window (or drag the tool) by hand in a COMPPROF=4 run.

## C03: the walk over every citizen (`src/game/Component/citizen_walk.h`)

**Cost.** `StatusBarUI::OnUpdateLayout` reads six fields of every citizen, then finds its `StatusIconComponent`
through the entity, its component array and the vptr of every component before it, to read one mask.

**Replacement.** `CitizenWalk::StatusIcon` reads the handle `CitizenComponent::statusIcon` (+0x280, beside
`description`). The fields of the citizen 8 ahead and the mask of the one 4 ahead are prefetched. `ProfessionUI::OnUpdate`
and the citizen loop of `TownHallUI::UpdateInventory` never leave the citizen, so they only get the prefetch.

**Why it is the same.** The mask is still read live, in the same order, so the float sums round the same. The handle
and `FindComponent` are both the first component of that type. A null handle asks `FindComponent`.

**Writers to respect.** `statusIcon` is written by the ctor (null), `Startup` (the same first-match find) and `Persist`
(the saved reference). Code that gives a citizen another `StatusIconComponent` must set the handle, which
`CitizenComponent::Update` already dereferences without a test.

**Checks.** `tests/unit/citizen_walk_test.cpp`. Shadow `CitizenStatusIcon`, expected 0.

**Not taken.** `TownHallUI::UpdateGeneral` with the prefetch: 72 us -> 71 us cold and 6 us -> 23 us warm, so it was
taken out again. `WorkPlaceUI::OnUpdateLayout` has the professions loop's shape and could take the same prefetch; it
was outside this work's files.

## C04: the inventory sorts (`src/game/Dialog/inventory_sort.h`)

**Cost.** Both comparators build two localized names per comparison, each a linear search of the string table.

**Replacement.** A row's name is looked up at its first comparison and kept until the sort ends. The row carries its
slot number in its unused padding (+0x14) while it moves; the padding is put back. Over 1,024 rows retail's sort runs.

**Why it is the same.** The table does not change during a sort, so each comparison answers as before, and the
unstable introsort makes the same swaps. A name is a reference to the table's own text: nothing is allocated either way.

**Writers to respect.** None: nothing outlives the sort.

**Checks.** `tests/unit/inventory_sort_test.cpp`: whole rows against retail's comparators on 4,000 random tables
(equal, empty, null and unknown names) and on all 19,683 assignments of nine rows. Shadow `TownHallSort`.

**Not taken: a name index beside every string table and sprite sheet.** It needs a generation bumped by every writer.
`SpriteSheet::m_sprites` is also filled directly after `AddSpriteInfo` (`saveload_draw.cpp`, and the mod dialog's
sheet), and a table reloaded at the same address and size would give a stale answer. What is left after the sort is
two lookups per shown row.

## C05: the stock count (`src/game/Dialog/town_inventory.h`)

**Cost.** `TownHallUI::UpdateAll` does up to three component finds per storage building, market, house and trading post,
and one inventory tree search per stored material. The tree searches are most of the time: they mispredict.

**Replacement.** One pass over the component array answers the three finds. `NodeMemo` keeps each material's tree node
for the length of the call. The components of the buildings ahead are prefetched. `UpdateInventory` also reuses the
`WorkPlaceComponent` it has just found instead of finding it again.

**Why it is the same.** The pass gives the first index of each type and looks at no component retail does not. The
counting loop writes only node counts, so the tree and the component sets are fixed. The temporary entity array still
grows as retail's does, so the allocations are unchanged.

**Writers to respect.** None: nothing outlives the call. A change that inserts tree nodes inside the counting loop must
drop the memo.

**Checks.** `tests/unit/town_inventory_test.cpp`: every type list of up to seven components, and the memo with more keys
than slots. Shadows `TownHallParts`, `TownHallNode`.

**Not taken: keeping each building's storage pointer across frames.** A freed building and a new one can share address,
id and component array, so it needs a hook in the `ComponentEntity` destructor, for a gain only this window sees.

## C06: the removal preview (`src/game/Player/removal_preview.h`)

**Cost.** `RemovalTool::Draw` tests every cell of the dragged rectangle, with no size limit: a search of the remover
template per cell, and up to five component finds for each cell a building covers.

**Replacement.** The drag description is found once per Draw. The answers that depend on the entity alone (a resource
the tool removes, road, building, posted work) are kept per entity in 64 slots for that Draw.

**Why it is the same.** Draw writes no entity, component, description or cell. `Map::TestPlacement` and the road tests
still run per cell, in the same order. `CanRemoveField` / `Road` / `Building` stay retail's and `CalcPath` calls them.
`FieldDrag`, `IsFieldTarget` and `FieldCellPasses` are `CanRemoveField` in parts: **change both together**.

**Writers to respect.** None: nothing outlives the Draw.

**Checks.** `tests/unit/removal_preview_test.cpp` tests the memo in Draw's order of questions.
`tests/unit/removal_field_test.cpp` compares the three parts with the real `CanRemoveField` over random templates, type
lists, entities and cells. Shadows `RemovalField` (the same comparison in game) and `RemovalEntity` (each kept answer
asked again).

**Not taken.** Prefetching the entities ahead: within noise over trees, slower over buildings. The overlay's own
cost (six terrain corners and six vertices per tile) is untouched and probably the larger half of a big drag.

## Measured: models only

One pass, Cachegrind, after streaming 24 MB through the caches. Last-level misses are the same at 4 MB and 16 MB.
Cachegrind does not model prefetching, so the prefetches show there only as instructions.

| loop | instructions | last-level misses |
|---|---|---|
| town status, 2,000 citizens, the icon 7th of 8 components | 265 k -> 163 k | 28.8 k -> 10.8 k |
| name sort, 40 rows, 100-entry table | 804 k -> 83 k | none in either |
| name sort, 150 rows, 400-entry table | 10.9 M -> 0.78 M | none in either |
| count sort, 40 rows, a third of them tied at 0 | 156 k -> 36 k | none in either |
| stock count, 1,000 buildings (80% houses), 48 materials | 607 k -> 502 k | 15.5 k -> 15.6 k |
| removal, 100x100 cells, 4,000 trees | 939 k -> 415 k | 31.7 k -> 31.7 k |
| removal, 100x100 cells, 256 buildings of 5x5 | 3.83 M -> 618 k | 11.6 k -> 11.6 k |

The removal rows leave out `TestPlacement` and the overlay. Sort rows are the mean of 100 sorts.

Clock, median of repeated passes on a shared 2.1 GHz Xeon, so rough. Cold = the records flushed from every cache:

| loop | warm | cold |
|---|---|---|
| town status | 93 -> 30 us | 790 -> 195 us |
| (the handle alone, no prefetch) | 54 us | 351 us |
| professions | 26 -> 24 us | 96 -> 55 us |
| stock count | 392 -> 63 us | 875 -> 259 us |
| removal, trees | 384 -> 157 us | 1160 -> 910 us |
| removal, buildings | 297 -> 39 us | 405 -> 190 us |
