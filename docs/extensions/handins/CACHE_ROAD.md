# CACHE_ROAD -- the road mesh rebuild and the region-pair distance

Faithful perf work: the same results by proof, unconditional, no toggle. Two changes are in
(sections 1 and 3); section 2 was built and reverted.

**No game run was done.** There was no game data on the machine. The proofs below are unit tests and harnesses
that link the real functions; the gate, the stress run and the COMPPROF=4 shadows are open.

## 1. The rebuild finds the road cells in a dense mirror

**The cost.** `WorldGeometry::RebuildRoadMesh` (0x1400af370) reads every 48-byte `MapCell` to test one byte,
`roadType` (+0x2A): 12.6 MB streamed on a 512 map. It runs when a builder finishes a road tile, when a road is
dragged, upgraded or removed, when a building's ground is flattened, and at load. It is a hitch, not a cost of
every frame.

**The replacement.**

| piece | what |
|---|---|
| `src/game/Action/road_cells.{h,cpp}` | `RoadCells::Index`: one `roadType` byte per cell, and the number of road cells of each mesh block. Pure, unit-tested |
| `src/game/Action/road_sidecar.{h,cpp}` | the live map's index: built on the first read, kept in step by `NoteWrite` |
| `RebuildRoadMesh` (`action_pf_road.cpp`) | skips a block without a road, and reads the type of a cell and of its neighbours from the index. `roadAlpha` still comes from the cell, for road cells only |

With no index the same loop reads the cells, which is retail's body. That is the case when the map is not
`size * size` cells in whole blocks.

**Why the mesh is the same.** A block without a road pushes no vertex, counts nothing and appends no batch. What
retail writes for it goes to the local batches, and the next block writes it again. The `SetSize(0)` there keeps
the buffers, so the sequence of MemAlloc and MemFree does not change either.

**Writers a future editor must respect.** Every store to `MapCell::roadType` calls `RoadSidecar::NoteWrite` right
after:

- `Map::PlaceRoadCell` (`Player/roadtool_calcpath.cpp`)
- `Map::RemovePendingRoad` (`Player/keystone_a_removalcalcpath.cpp`)
- `Map::FinishRoadCell`, the removal arm (`Action/action_pf_roots_road.cpp`)

A bulk rewrite of the cells (the load stream, a new grid, teardown) is seen through
`TerrainSidecar::Generation()`: it must call `TerrainSidecar::Invalidate`, as the three do today. A missed writer
draws a wrong road; the simulation never reads the index.

## 2. One rebuild where only the last one shows: built (ded47a0), reverted in review

**The cost.** `Map::FinishRoadCell` rebuilds the mesh twice for a finished tile, once inside
`Map::ResetTerrainHeights` and once at its end. A removal drag over a pending road upgrade rebuilds it once per cell.
Only the last rebuild shows, and the mesh was the same with the others dropped.

**Why it is out.** A dropped pass is dropped MemAlloc and MemFree calls on the game's arena. Objects allocated later
can then get other addresses, and the tick list walks entities in address order, so the simulation can part from
retail's. `WORKCAND.md` section 2 had that effect ruled acceptable for its own change; there is no such ruling for this
one. In the drag there is a second gap: a removal marker is registered between two cells, and a marker template with a
quarry or terraform component would dig there, before the postponed rebuild. That was not checked against game data.

With a ruling, `ded47a0` can be picked again; its `FinishRoadCell` half does not have the second gap. Section 1 already
makes each pass cheap in cache terms.

## 3. The region-pair distance beside its hash cell

**The cost.** A hit in `RegionPairCache::Find` (0x1400a5ac0) read a 16-byte cell of the hash mirror (4 MB), then a
24-byte entry of the ring (3 MB) for one 4-byte distance.

**The replacement.** The cell's four unused bytes hold the distance. `RegionPairIndex::Distance` answers `Find`
from that one line. `SetDistance` and `Insert` store it where `Store` stores the ring's. The ring and the tree keep
every value they had.

**Why the answer is the same.** The mirror already held exactly the live pairs. The distance of a live slot has two
writers, both in `Store`: a new entry and a pair already present. `Expire` and the ring-full eviction reset only a
slot whose key they erase. A pair stored with distance -1 answers -1, as an absent one does in retail.
**A new writer of `RegionPairEntry::distance` must call `SetDistance`.**

**Not done:** `BuildStructure::Execute` still descends the tree itself. It runs when a builder takes a slot of one
building, so there is nothing to gain that a measurement would show.

## Checks

- Unit, `road_cells_test.cpp`: the cells visited, their order, type and 3x3 mask equal a transcription of retail's scan
  on 300 random maps with 20 rounds of edits each, and on all 65,536 road patterns of a 4x4 map.
- Unit, `region_pair_index_test.cpp`: the distances equal the ring's through inserts, updates, evictions and expiries,
  in the small ring and in retail's full one.
- Harness on the real functions, 053a0f5 against each change, random towns and edits (scratch, not in the tree):

| real function | compared | result |
|---|---|---|
| `RebuildRoadMesh`, section 1 | every batch, vertex, index and counter after every edit, and the order and size of every MemAlloc and MemFree | identical |
| `Map::FinishRoadCell` | the same, and the cells and the heightmap | identical |
| `RegionPairCache::Find` / `Store` / `Expire` | every answer, with evictions and expiries | identical |

  The harness stubs what these call outside the road and path code. The review ran it again on the final source, with
  edits on the map's edges, bulk rewrites of the cells and maps that lose every road.
- COMPPROF=4 shadows, expected 0: `RoadSidecar` (every byte and block count at each rebuild) and `PairCacheIndex`,
  which now compares the distance too. They ran in the harness with 0 mismatches, not in the game.

`GeometryBatch::isDecal` (+0x5C) was left out of the comparison: retail never sets it for a road batch, it is what the
heap held.

## Measured under Cachegrind only

Last-level cache of 4 MB, 16 ways, 64-byte lines. Cachegrind models no prefetching and gives no time.

| per call | instructions before | after | last-level misses before | after |
|---|---|---|---|---|
| one rebuild, 512 map, 3,000 road cells (section 1) | 10.8 M | 7.2 M | 203,000 | 200 |
| one rebuild, 512 map, almost no road (section 1) | 4.2 M | 0.5 M | 197,000 | 80 |
| one `FinishRoadCell` (two rebuilds), 512 map, 3,000 road cells (section 1) | 20.4 M | 13.2 M | 384,000 | not kept |
| one `Find` that hits, full cache (section 3) | 128 | 115 | 0.55 | 0.03 |

The `Find` row includes the harness's own loop. In a run where three quarters of the lookups miss the cache and are
stored, section 3 removes about 4 % of the misses. With a 32 MB last-level cache none of the rows misses before or
after, and only the instructions change. A 256 map (3.1 MB of cells) fits 4 MB, so there it is instructions only too:
4.4 M to 3.6 M per rebuild with 1,500 road cells.

What is left of a rebuild is the mesh work, about 2,300 instructions per road cell. Keeping the batches of the blocks
that did not change would remove most of it, and needs the writers of the heightmap hooked. Not done.

## Open

- The Windows gate, the resave check and a stress run with COMPPROF=4.
- The time of a rebuild in a real town, on a CPU with a small last-level cache.
- A ruling on section 2, if it is wanted.
