# CACHE_OBJECT -- the resource table's walks and lookups

Faithful perf work in `src/engine/object/`: the same answers by proof, unconditional, no toggle. Three
candidates of the cache-locality survey (C27, C28, C29), one commit each.

**No game run was done**: the work was made on a machine without game data. The numbers are from a harness that
links the perf exe's own object files over a synthetic table (150 types, scattered objects, paths sharing their
first 20 to 30 characters). Open: the gate, the resave gate, and a debug run whose log has no
`[PathIndex] MISMATCH` line.

## C27: `ExternalFactory::FindNext` lists a type's rows once

**The cost.** `FindNext(typeId, prev)` (0x1800be9d0) enumerates one resource type by walking the whole
`_resources` tree: a node, the object's vptr, a virtual `Type()` and a type-tree descent per row. A storage panel
does it once when it opens, a town hall twice, a trading post twice or more. It is a hitch when a panel opens,
not a cost of every frame, and large only with large mod sets.

**The replacement.** `TypeRows` (`type_rows.{h,cpp}`) keeps the rows by exact type beside the tree. The first
`FindNext(typeId, nullptr)` after a table change lists the matching rows in key order; the later calls step
through the list. The list is sorted when at most one row in eight matches, else made by the in-order walk, so
a first enumeration costs at most about what retail's does. `FindNextRetail` is retail's body.

**Why the result is the same.** Retail returns the in-order sequence filtered by type. A row's type is its
object's class: `External::Load(path, existing)` and `OnVideoRestart` rebuild an object in place as the same
class. The type tree is final after `Factory::Startup`. Keys are unique under the tree's comparator
(`fold_index.h`), so the matching rows sorted by it are that sequence. `prev` is matched by its path, as in
retail, on every call.

**Retail's body runs when**
- the table changed since the list was made and `prev` is not null (a loop that loads resources never rebuilds
  the list per step);
- `prev`'s path is not exactly the key of a listed row;
- the tree's count differs from the rows seen here, a row has no object or key, a row's type is not in the type
  tree (retail faults there), or a second tree appeared.

**Writers.** A new one must call `TypeRows`:

| what | where | hook |
|---|---|---|
| a row is linked | `rtresset::InsertCore`, three sites, through `IndexesInsert` | `Insert` |
| a row is unlinked | `rtresset::Erase` (`Clean` has already deleted the object, so the hook does not read it) | `Erase` |
| every row is freed | `~ExternalFactory`, through `IndexClear` | `Clear` |

`row->external` is written only by `PairCtor`. `ext.resources` inserts through `ExternalFactory::Add`, so the hook
covers it. Code that changed an existing object's class in place, or added a type after `Factory::Startup`, would
break the proof.

**Threads.** The loader thread inserts while the main thread may enumerate, so `TypeRows` has its own lock. It is a
leaf: no resource code runs under it except `Type()`. The tree keeps the exclusion it had.

## C28: the reference table is looked up in key order

**The cost.** The read arm of `SerializeReferenceTable` (0x1800bcb60) descends `_resources` once per row, once per
save load. It was the one path lookup block PATHINDEX had not reached.

**The replacement.** The save writes its rows in key order, so `KeyOrderCursor` (`key_order_cursor.h`) tries the
row after the last one found, then the tree's hash index is asked. Retail's transcribed descent runs when neither
can answer.

**Why the result is the same.** The tree holds no two fold-equal keys, so a node whose key is fold-equal to the
search key is the node the descent ends on. The order of the save's rows is only a hint. The loop writes
`referenceId` and `_references`, never `_resources`: **a change that inserts or erases a resource inside this loop
must drop the cursor**. No other writer. `nullSearchKey` / `nullNodeKey` in the `[RefTable]` line now count only
the descents that ran.

## C29: `GetPathForReferenceId` reads an array

**The cost.** An integer descent (0x1800bf1d0) per id in the `[PreloadRefs]` loop, and per resource pointer of a
load while `ext.find_fastpath` is off.

**The replacement.** Saves number their resources 1..N, so `ReferenceSlots` (`reference_slots.h`) keeps the nodes in
an array. Only ids that arrive in that order are kept, so a damaged save cannot size it; any other id is searched
in the tree.

**Why the result is the same.** An entry is what the tree's insert returned for that id. A node's id and path are
written once and rotations move links only.

**Writers of `_references`:** `SerializeReferenceTable` (its free and its insert) and `~ExternalFactory`. Both
frees call `Clear`, the insert calls `Insert`.

## Checks

- Unit: `type_rows_test.cpp` (a transcription of retail's body against the list, on 400 random tables with
  inserts, erases, nested enumerations and loads inside the loop, plus each decline),
  `key_order_cursor_test.cpp` (1,500 random tables and saves), `reference_slots_test.cpp` (2,000 tables, half of
  them damaged).
- The debug exe runs retail's body behind every answer of the three and prints `[PathIndex] MISMATCH` on a
  difference (`resources/FindNext`, `resources/RefTable`, `references`). The harness with these four files built
  that way, 13,506 rows: 0 mismatches.

## Measured

Cachegrind, 4 MB 16-way last level; a 32 MB one gives nearly the same counts, because the harness empties the cache
before each measured pass. Time is the best of the runs on the cloud container, cold cache. Neither is a game
measurement.

| 13,506 rows | instructions | last-level misses | time |
|---|---|---|---|
| `FindNext`, a type with 269 rows: retail | 1.82 M | 35.8 k | 3.5 ms |
| first time after a table change | 1.01 M | 1.6 k | 0.2 ms |
| again | 0.05 M | 0.7 k | 0.1 ms |
| `FindNext`, a type with 4,077 rows: retail | 9.87 M | 46.3 k | 4.5 ms |
| first time | 4.72 M | 36.0 k | 4.5 ms |
| again | 0.82 M | 9.2 k | 0.3 ms |
| `SerializeReferenceTable` read arm: before | 235.7 M | 86.5 k | 19.4 ms |
| after | 92.2 M | 90.2 k | 11.4 ms |
| `GetPathForReferenceId(1..N)`: before | 12.8 M | 30.4 k | 2.1 ms |
| after | 12.1 M | 32.1 k | 0.8 ms |

- C27 at 376,420 rows (a MegaMod-sized table): 130 ms retail, 9 ms the first time, 0.7 ms again; for a type with
  a third of the rows 150 ms, 147 ms, 10 ms. At 3,429 rows: 0.85, 0.07 and 0.01 ms.
- C27's insert hook costs about 110 instructions per row, 0.8 % of the harness's table build.
- **C28 and C29 do not lower the misses**: each row's node and path are read either way. C28 saves the string
  compares. C29 saves about 1 ms per load at this size, and gives the CPU independent loads instead of a chain.
