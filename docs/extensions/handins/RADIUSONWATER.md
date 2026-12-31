# RADIUSONWATER hand-in

Branch `ext/radius-on-water`, on `main` ff4a6c9f1. The task: a player's report that a fishing dock placed
over open water shows no work circle, where the original game showed "a darkened circle" when zoomed out.
**Result: `ext.radius_on_water`, class A, on by default.**

## 1. What retail does
A work circle is a terrain decal (`RadiusDescription::AddHighlight` 0x140055430 through
`WorldGeometry::AddDecal` 0x1400b0d80). Its quads take their height from the heightmap
(`FillRoadVertex` 0x1400acaa0), so over a lake or a river the circle lies on the bed. Two things then hide it:

* the decal pixel programs tint a submerged pixel toward a fixed dark blue (0 at z = -0.75, full at -2.25);
* the decal is in the Blended list with sort term 3, before the water ranges (0x3900 | index, 0x4000 | index).
  The water finishes with `lerp(frame, lighting, frame.w)`, and the frame's alpha is the bed's depth, so
  over a deep bed the water replaces the frame, circle included.

Seen in a RenderDoc capture of a `/profile:faithful` run (seed 12345, the demo fishing dock, its panel held
open): the circle is in the colour target across the river before the frame copy and gone after the water
ranges. On land and in the shallows it shows.

The "darkened circle" of the report is retail bug 32 (`docs/retail_bugs.md`): the decal's tint is applied
after the fog, so in thick fog (zoomed far out) the submerged circle stays dark while the scene round it
turns grey. `fix.decal_fog_order` (on by default) removes that, and with it the only trace of the circle
over water. Faithful, zoomed out to 220: a dark ring across the river; the settings profile: none.

## 2. What the extension does
With the row on, a work circle

* sorts after the water: its first sort term is `kSortKey` 0x5ffe instead of 3
  (`WorldGeometry::AddDrawItems`), above the water ranges and below ext.better_water's shore strip (0x5fff);
* is drawn with each vertex under the surface lifted to it and given a level normal: `WorldGeometry::Draw`
  hands the batch to `RadiusOnWater::Draw`, which fills the dynamic vertex buffer with the lifted copy
  instead of the batch's bytes. The render state is the circle's own, depth test included, so a tree or a
  building in front of the circle hides it as in retail.

**The surface.** The water is not one plane: each river body and each lake has its own
(`water_contour_mesh.cpp`: -192 - body, feature - 191, in 1/256), and the ranges write depth. The surface
is `SurfaceFor(highest plane of the map's water mesh)`: 2 / 256 above it, never below `kSurfaceRaw` (6 / 256
above the -0.75 waterline, where the decal program's underwater tint is 0, so the circle keeps its
colour) and never above the ground level 0. `NoteWater` reads the mesh when `AddDrawItems` emits a lifted
circle and the mesh's block or count has changed.

The batch is not changed: the decal list a save writes is retail's (class A). ext.draw_batch leaves a
lifted circle out of its merged decal runs, so the one draw path makes the lift.

**What was tried first** (the user's looks at a build, 2026-12-30):

1. Sort term 0x6000 (after the shore strip), depth test on: the circle was cut along the banks, on ground
   that looks dry.
2. The same with the triangles under the surface drawn without the depth test: the gaps on the banks
   stayed, and the circle showed through the trees standing in front of the water.
3. Retail's place in the order, lifted, plus a second draw writing `frame alpha * (1 - circle)` so the
   water's `lerp(frame, lighting, frame.w)` keeps the circle: complete and hidden by trees, but seen
   through the water's refraction, faint and rippled. Dropped: the task was a circle on top of the water.
4. This one. With the circle sorted below the shore strip the banks are whole. The strip draws along the
   banks with the water's state; that it was what cut the circle is inferred from the order change, not
   proven with a capture.

**Which decals.** `GeometryBatch::alternateKey` alone does not say "work circle": a building's ground decal
can carry it too (`DecalDescription::_flagB`). A circle is known by its material, the one a
`RadiusDescription` carries, noted when `AddHighlight` uses it (`NoteMaterial`, a table of 16). A circle
that came out of a save is lifted from the first time any circle with its material is added in the session.

## 3. Files
| File | What |
|---|---|
| `src/ext/radius_on_water/radius_on_water_math.h` | the surface, the lift and the sort term (pure) |
| `src/ext/radius_on_water/radius_on_water.{h,cpp}` | the material table, `NoteWater`, `Lifted`, `Draw` |
| `src/game/Game/geometry_draw.cpp` | two seams: the sort term (with `NoteWater`), the lifted draw |
| `src/game/Player/tool_base_highlight.cpp` | one seam: `NoteMaterial` in `AddHighlight` |
| `src/ext/draw_batch/draw_batch.cpp` | a lifted circle is not a run's item |
| `tests/unit/ext_radius_on_water_test.cpp` | the row and the rules |

## 4. Limits
* The circle over water lies on one level surface: it does not follow waves, and ext.winter_ice's ice
  (drawn with the water ranges) is under it.
* On a map whose highest lake plane is well above the waterline, the circle over a lower river floats that
  much above it (at most 0.75 of a cell, at ground level).
* ext.better_water's shore strip is drawn over the circle where the two meet on a bank.
* A terrain change that rewrites the water mesh in place (same block, same count) is not seen by
  `NoteWater` until the block or count changes.
