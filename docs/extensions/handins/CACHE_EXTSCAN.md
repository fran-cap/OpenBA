# CACHE_EXTSCAN -- the extensions' whole-map scans

Four scans of ours that streamed the map, the heightmap or every entity to find little or nothing new. Same
results by proof, no toggle. All four are extension code; no retail state is written and no retail body changed.

**No game run was done.** The numbers are Cachegrind's, on a model of each loop. The COMPPROF=4 shadows are
compiled in and have not run in a town.

| # | scan | when | replacement |
|---|---|---|---|
| C16 | `ext.winter_ice`: buildings standing in water, trading posts | every 60th frame while there is ice | `winter_ice/building_scan.h` |
| C18 | `ext.better_trees`: the trees that drop leaves | a 16th of the map a frame, months 5.8 to 9.5 | `better_trees/tree_blocks.h` |
| C19 | `ext.map_overlays`: the heightmap's hash, lowest and highest ground | every frame with a view on the terrain | `map_overlays/overlay_ground.h` |
| C20 | `ext.map_overlays`: Stock, Services, Natural | every 60th frame with such a view open | `map_overlays/component_kinds.h` |

## C16: the ice's buildings

**Cost.** `CollectBuildings` streams 262,144 cells of 48 bytes on a 512 map and walks the components of every
occupant, trees included, for lists that are nearly always the last ones.

**Replacement.** Per 16x16 block: which cells are occupied, which of those are water, which are blocked, and the
posts met. A block is read again when its `CellStamp` moved. When only `StillTerrain::g_epoch` moved (it also
moves when a floor is laid), the occupied land cells are tested against the heightmap from the kept bits; the
cells are not read. Nothing moved: 1,024 stamps are read.

**Why the same.** Blocked depends on a cell's occupant, blocker and type and on the heights. A post is met first at
its lowest cell; that cell is kept per block and sorted, so the posts keep the order of the walk (the mask's key
compares them in order). Whether an entity is a post is fixed for its life (below).

`TakeWalkSet` (once a freeze, and its answer reaches the sim and the save) keeps the plain walk, which is
also the shadow's reference. Its copy of the terrain types and `AddPostChannel`'s are now
`TerrainSidecar::Types()`, with the copy as the fallback.

## C18: the leaves' trees

**Cost.** One occupant pointer read from each of 16,384 cells a frame, then two component walks per occupied cell.
The per-frame distance test then streamed 36-byte records to read 12 bytes of each.

**Replacement.** Per block, the entity and `ModelComponent` of each occupant with a `NaturalResourceComponent`, made
again when the block's stamp moved, visited in ascending cell order. `TreeList` holds positions and crowns apart.

**Why the same.** Only what the cells and the entity's identity decide is kept. `modelId`, `meshIndex`, the first
material, the transform and the world box have no write clock and are read for every tree on every pass, as before.
The order is the walk's, so the test against the last eight trees, the float sum of the ground and the leaves'
steps see the same sequence.

**Lifetime.** The kept pointers are used only while the cell still names the entity, where the old walk followed the
same pointer. An entity that leaves a cell is a cell write.

## C19: the overlay's ground

**Cost.** A 512 map's heightmap is 1025x1025 int16: 2.1 MB hashed every drawn frame.

**Replacement.** `ArmTerrain()` hands the draw the terrain clock; the draw hashes only when the clock, the array or its
size changed. It is called from `Ext::GroundDraw()`, on the main thread after the frame's steps on both the plain
and the render-pipe path, so an edit shows in the same frame as before. (`RenderFrame` runs before the steps and
would be a frame late.)

**Threads.** The draw may run beside the next frame's steps. The clock it holds was taken before those writes, so
they move the clock past it and the next draw hashes again. The store is a release, the load an acquire.

## C20: the instant views

**Cost.** Every entity, its component array and every component, with a virtual `Type()` call each, to find a few
hundred buildings among tens of thousands of trees.

**Replacement.** A memo of one walk, by template: how many of its sub-descriptions make a component, and which
wanted kinds are among them. An entity with exactly that many components and no wanted kind is passed over without
reading its components; the others are read until the wanted kinds are found. The memo dies with the walk, so
there is no state to keep in step and no writer list.

**Why the same.** The constructor and the load leg of `Persist` are the only code that fills `_components`. After either,
an entity whose count equals its template's carries exactly the template's types. An entity from an old save of a
changed mod has another count and is read in full.

**Declined: Land and Fish.** Land reads `blocker`, `footprintCount` and `terrainType`, the last two in neighbouring bytes,
so the sidecar would save no line. `footprintCount` and `influenceCounts` have no write clock, and adding one means
hooks in retail bodies for a view that is off by default and rebuilt once a second.

## What a future editor must respect

- **A store to `MapCell::blocker`, `occupant` or `terrainType` calls `CellStamp::NoteWrite`** (C16, C18). The list is in
  `src/game/Game/cell_stamp.h`; it was swept again here, with the stores through a pointer
  (`keystone_a_map.cpp`, `terraformcomponent.cpp`, `pasturecomponent.cpp`), and nothing was missing. The two stores
  without a note (`gamegrid_serialize.cpp:266`, `ext/terrain_resort`) are in the load, before its `Invalidate()`.
- **A store to `terrainType` also calls `TerrainSidecar::NoteWrite`** (the channel and the walk set).
- **A store to `WorldGeometry::_heights` is followed by `StillTerrain::Bump()`** (C16, C19). Swept: `terraformcomponent.cpp`
  (two), `quarrycomponent_deform.cpp`, `action_pf_roots_road.cpp`, `brush_tool.cpp` (paint, undo), `worldgen.cpp`,
  `geometry_serialize.cpp`, `serialize_arrays.cpp`.
- **An entity's component list is fixed after its constructor or its load** (C16, C18, C20). Code that adds, removes or
  replaces a component of a standing entity breaks all three.

## Checks

- Unit, against a transcription of the old walk: `ext_building_scan_test.cpp` (3,600 random steps over 60 maps, all 10,000
  maps of 2x2 cells), `ext_tree_blocks_test.cpp` (7,680 random slices, runs of cells starting and ending anywhere),
  `ext_overlay_ground_test.cpp`, `ext_component_kinds_test.cpp` (every template of three sub-descriptions, new and
  loaded from every saved list of up to three). The first two run over the real `CellStamp`.
- COMPPROF=4 shadows, expected 0: `WinterIceBuildings`, `FallingLeavesTrees`, `OverlayGround`, `OverlayKinds`.
  Not run.

## Measured under Cachegrind only

A model: 512 map, 40,302 entities (six components a tree, allocated in scattered order), the caches emptied before each
operation. The two block scans, the ground summary and the kinds are the real headers; entities and components
are stand-ins. Per operation, 4 MB last level (16 MB gives the same within 0.2%):

| operation | instructions, thousands | last-level data misses |
|---|---|---|
| C16 plain walk | 12,697 | 505,871 |
| C16 nothing written | 5 | 141 |
| C16 the terrain clock moved | 4,071 | 7,989 |
| C16 100 cells written, in as many random places | 1,468 | 47,941 |
| C18 one slice, plain walk | 1,214 | 42,983 |
| C18 one slice, 100 cells of the map written each frame | 1,114 | 29,897 |
| C18 the distance test, before | 479 | 22,225 |
| C18 the distance test, after | 479 | 7,412 |
| C19 a frame, before | 2,560 | 32,839 |
| C19 a frame, the ground still | 0 | 3 |
| C20 Stock, before | 19,783 | 307,273 |
| C20 Stock, after | 935 | 57,992 |

Cachegrind models no prefetching, which flatters the gain on the sequential streams (C19, the cell stream), and
gives no time. C18's slice is the smallest gain: each tree's model is still read.

Open: the four shadows in a real autumn and winter with a view open, how many blocks a busy town writes between two
ice scans, and frame times.
