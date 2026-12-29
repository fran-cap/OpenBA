# CACHE_ASSIGN -- the PathGraph drain's two passes with less memory traffic

Faithful perf work: the same assignments and moves by proof, unconditional, no toggle. **No game run was done**:
everything below was checked in unit tests and on a model, not in a town.

Both passes run in one tick every 300 sim seconds (`PathGraph::ProcessPaths`, when the last pair is done). They are
a hitch, not a cost of every frame.

## 1. `PathGraph::AssignCitizens` (0x1400d43b0): one row of costs per home

**The cost.** Every idle citizen (nearly every adult) asked its cost to every staffed workplace. Each ask read two
48-byte map cells twice and probed the pair table, and its answer became a 24-byte record in a vector of its own
per workplace, sorted afterwards. The cost depends on the citizen's home alone, so the residents of one home asked
the same questions. Then each assignment read the first record of every workplace.

**The replacement** (`src/game/Component/assign_candidates.{h,cpp}`, `FillCostRow` in `citizen_assign_citizens.cpp`):

| piece | what |
|---|---|
| a row | one 4-byte cost per workplace, made once per home |
| the workplaces' cells | region, type bit and zone, read once a call |
| a rank | a citizen's place in retail's idle set, so `(cost, rank)` orders as `(cost, citizen)` |
| the heaps | per workplace, one 8-byte `{cost, the home's first idle citizen}` per home, in place of the sorted records |
| the first nodes | two dense arrays, cost and rank per workplace: the scan after each assignment reads only these |

**Why the picks are the same.**
- Within one row the least `(cost, rank)` still idle is the row's first idle citizen, so the least entry over the
  rows is retail's first tree node. A citizen that leaves only makes its row's true entry larger. The least entry is
  therefore refreshed until it names its row's first idle citizen, and it is then the least of all.
- `PathGraph::RegionPairCost` answers 0 for a pair the cost table does not hold and stores the cost, so the next
  query answers differently. A row with such a miss is used by its one citizen only. The home's next resident makes
  a new row, in retail's query order. `fix.commute_cost` goes through the same line (`CostBetween`).
- A missed pair is searched (`CalcDistance`), and the search first rebuilds the map blocks whose terrain changed
  (`RegionGraph::Flush`), which gives their cells new region ids in the middle of the pass. Retail reads the ids at
  each ask. So after a rebuild (`RegionSearch::Stats().graphChanges` moved) the workplaces' region ids are read
  again, also within the row being made, and no earlier row is shared any more (`home_rows.h`).
- Costs compare as signed numbers. The queue, the scores and their float expression are unchanged.
- The pass draws no random number after phase 2, and phase 2 is untouched.
- The invariant above `AssignCitizens` (open seats never outnumber the idle citizens) is as load-bearing as before.

**What a future editor must respect.** Nothing outlives the call: the scratch is kept for its memory only. Inside
the call the rows trust that no home, home position, map cell (`terrainType`, `zone`), ice set or stored pair cost
changes, and that a `regionId` changes only in a `RegionGraph::Flush` that ends in `RegionSearch::NoteGraphChanged`.
The writers that run are `NormalizeMismatched`, `CitizenComponent::SetWorkplace` (with
`WorkPlaceComponent::Detach` / `Attach`, entity events 2 and 3, status icons) and `CostAdd` for an absent pair. None
touches those fields (the map writers answer events 1 and 4 only). A new write there breaks the rows.
`CellsJoined` repeats the test of `Map::ValidateCell` for `PathBits::Walk`: **change the two together**.

**Reference.** `RegionPairCost` stays whole. COMPPROF=4 checks `AssignCostRow` (each citizen's row against one
`RegionPairCost` per workplace, expected 0) and, as before, `pathgraph_assign_seq` (the picks against a tree per
workplace). The `[Stress::pathgraph]` counts still count one query per citizen and workplace.

## 2. `PathGraph::ReassignWorkers` (0x1400d62a0): a pair's cells found once

**The cost.** For every occupied x empty single-household residence, `Entity_ReassignCost_6c60` found the empty
one's node again and, for each worker of the occupied one, the workplace's anchor cell (component scans, node
counts, a transform). It matters only on the first drains: HITCH_PATHGRAPH and HITCH_DRAINSPLIT record 1.2 to 4 ms
there and about 0.1 ms once no residence is empty.

**The replacement** (`src/game/Component/relocation_scan.h`): the empty residences are a sorted array with their
cells beside it. An occupied residence's counted workers, with their workplace cells, are read when it is reached.

**Why the moves are the same.**
- `EntityAnchorCell` draws one random number for a workplace with several nodes and throws it away. The draws are
  kept: per worker, per destination, in order, also when the workplace cannot be reached. The call that finds the
  cells makes the first destination's draws. Neither `ValidateCell` nor `CalcDistance` draws, so that these now
  fall before the first destination's distance queries cannot be seen.
- `ValidateCell` and `CalcDistance` are asked for the same pairs in the same order, so the region-pair cache fills
  the same way.
- Destinations are walked in the same key order with the same strict compare.

**What a future editor must respect.** The worker list must be read when its residence is reached, because an
earlier move changes the roster. The destination cells trust that nothing in the pass moves a building: the
writers there are `SetHome` (rosters, posted work, icons, sound) and the storage `AddItem` / `SubtractItem`. A new
random draw inside `ValidateCell` or `CalcDistance` would break the order of the draws. `CollectWorkers` and
`ResidenceCell` repeat the tests of `Entity_ReassignCost_6c60`: change them together.

**Reference.** `Entity_ReassignCost_6c60` is still phase 1's body. COMPPROF=4 runs both searches from the same
random state and checks the choice and the state left behind (`ReassignNearest`, expected 0).

## Checks

- `tests/unit/assign_candidates_test.cpp`: equal to one tree per workplace on 4,000 random towns (shared homes, one-
  citizen rows, ties, negative and unreachable costs) and on all 69,066 towns of four citizens, two workplaces and
  three costs; the leftover order of phase 5B too. `CellsJoined` equals `ValidateCell`'s test for every pair of types.
- `tests/unit/home_rows_test.cpp`: every citizen's row, the stored pairs and the searches equal one ask per citizen and
  workplace on 20,000 random towns with missed pairs and with regions renumbered during the pass.
- `tests/unit/relocation_scan_test.cpp`: the choice, the draws, the walk tests and the distance queries equal a
  transcription of retail's loop on 20,000 random towns.
- The tests cover the pure parts. `FillCostRow`, `CollectWorkers` and `ResidenceCell` read live entities and are
  checked only by the two COMPPROF=4 shadows (`home_rows_test.cpp` has its own copy of `CostRowSource`). Shadow run
  (stress town, 6,000 frames, faithful): `AssignCostRow` 1,387 checks, `pathgraph_assign_seq` 3, `ReassignNearest`
  762, 0 mismatches each.

## Measured under Cachegrind, on a model

The model (not in the tree) has a 512 map of 48-byte cells, 0x290-byte citizens and scattered entities of ten
components. It runs the real `assign_candidates.cpp`, `relocation_scan.h` and `path_cost_index.cpp`; everything else
is a small stand-in, with a cold cache at the start. Before and after gave the same result in every row. Last-level
misses are for 4 MB / 16 MB, 16-way.

| pass | size | instructions | first-level misses | last-level misses |
|---|---|---|---|---|
| assign | 1,201 citizens, 400 homes, 54 workplaces | 25.1 M -> 5.0 M | 141 k -> 56 k | 45 k -> 25 k / 45 k -> 25 k |
| assign | 2,000 citizens, 650 homes, 500 workplaces | 357.7 M -> 48.0 M | 5,607 k -> 540 k | 1,276 k -> 291 k / 866 k -> 204 k |
| reassign | 1,200 citizens, 400 homes, 60 empty | 25.2 M -> 12.4 M | 334 k -> 100 k | 21.0 k -> 21.0 k / same |
| reassign | 1,200 citizens, 400 homes, 200 empty | 83.6 M -> 40.0 M | 1,178 k -> 334 k | 33.6 k -> 33.6 k / same |

The second pass saves work, not last-level misses. The model leaves out the region searches behind `CalcDistance`,
which dominate the real first drain, so its real gain is smaller than the table shows. Cachegrind models no
prefetching and gives no time.

Open: a stress run's `[Stress::pathgraph]` ticks before and after, one COMPPROF=4 leg for the two new shadows, and
the gate and the resave check on Windows.
