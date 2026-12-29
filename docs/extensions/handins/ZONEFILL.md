# ZONEFILL -- `Map::FillZones` on dense arrays

Faithful perf work: the same zones by proof, unconditional, no toggle.

## The cost

`Map::FillZones` (0x14009c480) relabels the walkable zones of the whole map when a walkable cell became
unwalkable or the reverse, on the main thread, before the next reader of a zone. Retail floods over the cell
array: 48-byte `MapCell` records of which it uses `zone` (+0x26) and `terrainType` (+0x29). On a 512 map one
fill streams 12.6 MB to use 0.8 MB, so on a CPU with less L3 than that it reads RAM, and leaves the cache cold
for the frame around it. It is a hitch after a building is placed or removed, not a cost of every frame.

## The replacement

| piece | what |
|---|---|
| `src/game/Action/zone_fill.{h,cpp}` | `ZoneFill::Label`: one byte per cell in (walkable), one word per cell out. Pure, unit-tested |
| `FillZonesDense` (`action_pf_roots_road.cpp`) | makes the walkable bytes from the terrain sidecar and ext.walk_on_ice's set, labels, then writes `cells[].zone` where it changed |
| `FillZonesRetail`, `Map::FillZone` | retail's bodies: the fallback, and the reference under COMPPROF=4 |

`MapCell::zone` stays the field every reader reads. The labels last written are kept, so a fill that changes a
few cells writes a few cells. They are trusted only for the same cell array, count and
`TerrainSidecar::Generation()`, which moves on every bulk rewrite of the cells (world build, load, teardown). The
writers of `zone` are this fill, the array's resize and the load stream, and the last two are bulk rewrites.
When the kept labels are not trusted, or a new pocket near the map's first row renumbers a large zone, the fill
also writes those cells: at most one pass over the array.

**Why the labels are the same.** A zone is a set of horizontal walkable runs, and a run is always zoned whole. From a
run retail queues the unzoned walkable cells of the rows above and below, one column wider than the run (so zones
pass diagonally), but never wider into the first or the last column. That strict bound makes the rule
one-sided at the edges, so it is kept as it is. The set reached from a seed does not depend on the order cells are
taken in, which is why a stack replaces retail's linked queue, and one queued cell per run is enough because the
run's other cells are dropped once it is zoned. Seeds are taken in retail's order, so the numbers match.

Retail's body still runs when the array is longer than `size * size` (`Map::CellsCoverSize`), when the walk_on_ice
set belongs to another array, or when the sidecar has no memory.

## The terrain sidecar had two writers missing

The fill trusts the sidecar for every cell, so its writer list was checked against the callers of
`PathfinderThread::SetCellTerrain`, which every terrain type change also calls. `terraformcomponent.cpp` stores the
type through a pointer in two places and told neither the sidecar nor the cell clock. The walk-speed read could see
the old type there, and the biome memo an old answer. Both now call `NoteWrite`.
**A new writer of `MapCell::terrainType` must call `TerrainSidecar::NoteWrite`**, or zones go wrong too.

## Checks

- Unit (`tests/unit/zone_fill_test.cpp`): equal to a transcription of retail's fill on 3,000 random maps and on all
  65,536 maps of 4x4 cells.
- COMPPROF=4 shadows, expected 0: `ZoneFill` (every label against retail's fill, detail = the first wrong cell) and
  `ZoneFillWritten` (the kept labels against the cells).
- Harness on the real `Map::FillZones`, 100 fills with edits, freezes, thaws and rewrites between them: 0 mismatches.

## Measured under Cachegrind only

One fill of a 512 map with about half its cells walkable, last-level misses in thousands (8-way 32 KB L1D):

| last-level cache | 1 MB | 4 MB | 8 MB | 16 MB |
|---|---|---|---|---|
| retail's fill | 505 | 498 | 420 | 0 |
| dense fill, a few cells edited | 25 | 0 | 0 | 0 |

Instructions per fill 22.0 M -> 13.1 M. Cachegrind models no prefetching and gives no time. Open: the stress run's
`ph_fillzones_ms` and hitch report on a small-L3 machine, and the shadows in a real run.
