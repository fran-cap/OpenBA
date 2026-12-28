# CACHE_COMPS -- cache locality of the building and herd components

Faithful perf work: the same results by proof, unconditional, no toggle. **The game was not run.** The build, the
unit tests, the acceptance script and Cachegrind are the only checks behind this note.

All seven places run from slot 9, which the buckets visit at most 80 times per simulation tick for the whole town.
None is a frame-time problem in any profile on record, so expect no visible change in the stress run. What the
changes save is the cache the rest of the frame then keeps.

| | place | change | tick work saved |
|---|---|---|---|
| C22 | `PopulationComponent::Update` (0x140054070) | habitat scans remembered per cell | most of the scan |
| C23 | `Map::StampCellRefs` (0x14009f770) | row order, store only a different value | write-backs, L1 misses; more instructions |
| C24 | `Map::HasIdentityInRect` (0x14009fb60) | row order | L1 misses only |
| C25 | `PastureComponent::Reproduce` (0x140127370) | walks only after an event | most of the walk |
| C26 | `DiseaseComponent::CheckCure` (0x1400481b0) | stops at the first plant | the component searches |
| C33 | `CropFieldComponent::State10PerFrame` (0x140119fd0), `OrchardComponent::TryHarvest` (0x140051580) | no second validation, no second growth walk | about 40% of the instructions |
| C34 | `ResidenceComponent::HeatTick` (0x140129970) | food and fuel in one walk | about 40% of the instructions |

## C22: habitat scans

**Cost.** Each call rescans 1/16 of the habitat cells, 16,384 map cells of 48 bytes on a 512 map with 8-tile blocks.
It runs only while the description's `_rescan` is set. The default is off, and the shipped value was not checked.

**Replacement.** `src/game/Component/habitat_memo.h` keeps the density and the `CellStamp` clock of each cell's last
scan. When no cell of the block has a newer stamp the density is taken from there; the clamp and the cursor run on
both paths. `ScanHabitability` is unchanged and is the miss path, `Startup`'s path and the COMPPROF=4 reference.

**Why the same.** The scan reads the block's `terrainType`, whether its `blocker` is null, and the numbers in
`HabitatMemo::Key`. It draws no random number and allocates nothing. The table belongs to the key and not to a
component, so a component's death and a load need no hook.

**Writers to respect.** Every store of `MapCell::blocker` or `terrainType` calls `CellStamp::NoteWrite`; the list is
in `src/game/Game/cell_stamp.h`. The one direct store without it, `Ext::TerrainResort::HealAllOnLoad`, runs before
the load's `CellStamp::Invalidate`. A new input of `ScanHabitability` must join the key.

## C23, C24: a footprint's `lastGrownDescription`

`src/game/Game/cell_rect.h`. Retail walks down the columns, and on a 512 map one column falls into a single L1 set.
A stamp gives every cell the same value and reads nothing else, and "is there any" has no order. A pasture's cells
nearly always hold the value already, so the compare keeps their lines clean. Nothing is mirrored: no writer list.

The stamp executes more instructions than before (a compare per cell). Its gain is the write-back it no longer causes,
which Cachegrind does not count.

## C25: reproduction

**Cost.** Per animal the walk reads the livestock component, its entity, the component array and the components up to
the `AnimalComponent`, to test bit 21 of its `_flags`. An animal sets that bit once per offspring term.

**Replacement.** `src/game/Component/breed_scan.h`: one global count goes up at every event that can give a pasture an
animal with the bit set, and a pasture skips the walk while the count is the one from before its last full walk.

**Why the same.** A full walk leaves the bit clear on all the pasture's animals. Without the bit the walk writes
nothing, spawns nothing and draws nothing. A birth calls `SetPasture`, so its pasture walks once more.

**Writers to respect.** Each of these calls `BreedScan::Note()`, and so must any new one:

| event | where |
|---|---|
| bit 21 is set | `AnimalComponent::Update` (`animalcomponent.cpp`), the only setter |
| an animal joins a pasture | `LivestockComponent::SetPasture` (`pasturecomponent_states.cpp`) |
| the flags are loaded | `AnimalComponent::Persist` (`animalwave_serialize.cpp`) |
| the animal list is loaded | `PastureComponent::Persist` (`pasturecomponent.cpp`) |

The other writers of an animal's `_flags` touch bits 20, 22 and 23 only. A forgotten call delays a birth until the
next event anywhere in the town. That is a divergence, and the shadow `BreedScan` reports it.

## C26: cure check

`CheckCure` counts the plants of an infested field and asks only whether the count is 0; it now stops at the first.
The tile list is still built and freed as in retail. Its allocations shape the free lists, and the update order can
follow entity addresses (AMBMEMO). There is no separate unit test: the change is one `break`.

## C33: crop field and orchard ticks

`State10PerFrame` validates the slots, counts them and then calls `Maturity`, which validates them again. Only reads
lie between, so it now takes the mean directly. When every slot is done it has requested a transition, which can
tick the state machine; retail's call stays on that path. `Maturity` itself is as before for its other callers.

`TryHarvest` asked `GetGrowth() > 0`, and on a no asked `GetGrowth() > 0.99`. The second answer is then also no.

Not done: fusing the validation, the count and the sum. The later passes read lines the first one has just loaded.
The bodies need the live world, so there is no unit test.

## C34: residence heat tick

`src/game/Component/residence_stock.h` sums food and fuel in one walk over the storage rows, and the storage and
status icon components are found once for steps 3 and 4. `SetFlag` changes no row, and its calls keep retail's order.
The burn step still finds the storage and reads the live rows. `GetFoodCount` and `GetFuelCount` keep their other
callers; a change to either (or to ext.restricted_foods' test in it) must be made in `CountHomeStock` too.

## Checks

- Unit tests against transcriptions of retail's bodies: `cell_rect_test.cpp` (every rectangle of a 6x6 map, 4,000
  random ones), `habitat_memo_test.cpp` (the real `CellStamp`, five block sizes), `breed_scan_test.cpp` (a model town
  of 300 pastures), `residence_stock_test.cpp`. The two memo tests also show that a missing note is noticed.
- COMPPROF=4 shadows, expected 0 mismatches: `HabitatMemo`, `BreedScan`, `CropMaturity`, `ResidenceStock`.
  **None has been read in a real run yet.** C23, C24, C26 and the orchard have no shadow.

## Measured under Cachegrind only

One round of each loop. C22 to C24 run this tree's headers over a 512 map; retail's side is a transcription. The
other rows are **models** of the loops over scattered 64-byte-aligned objects, not the exe's code. 12 MB of other
data is read between rounds. L1D is 32 KB, 8-way. Misses are data misses, for a 4 MB and a 16 MB last level.

| round | instructions | L1 misses | LL misses, 4 MB | LL misses, 16 MB |
|---|---|---|---|---|
| C22: one call, 10 map writes before it | 261k -> 61k | 12,375 -> 1,290 | 12,297 -> 1,253 | 12,294 -> 693 |
| C23: 40 pastures of 20x20 | 49k -> 86k | 16,012 -> 12,192 | 12,083 -> 12,083 | 386 -> 386 |
| C24: 200 fields of 15x15, no match | 300k -> 303k | 45,113 -> 34,628 | 31,363 -> 31,363 | 10,816 -> 10,814 |
| C25: 40 pastures of 50 animals, an event every 8 rounds | 106k -> 14k | 18,309 -> 2,345 | 18,303 -> 2,351 | 6 -> 9 |
| C26: one field, 225 plants (tile list left out) | 10.6k -> 0.1k | 1,605 -> 8 | 1,611 -> 15 | 0 -> 0 |
| C33: 20 fields of 225 crops | 550k -> 312k | 81,493 -> 42,958 | 37,257 -> 37,257 | 5,877 -> 5,875 |
| C34: 500 homes, 5 rows each | 287k -> 163k | 9,070 -> 9,091 | 8,656 -> 8,656 | 0 -> 0 |

A round is far more than one tick visits. Cachegrind models no prefetching and gives no time. Not measured: the exe,
write-backs, and the second growth walk of `TryHarvest`.
