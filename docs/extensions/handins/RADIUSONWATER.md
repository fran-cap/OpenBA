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

* sorts after the water: its first sort term is `kSortKey` 0x6000 instead of 3
  (`WorldGeometry::AddDrawItems`), above the water ranges and ext.better_water's shore strip (0x5fff);
* is drawn with each submerged vertex at the water's surface (`kSurfaceRaw`, 6 / 256 above the -0.75
  waterline) and a level normal: `WorldGeometry::Draw` hands the batch to `RadiusOnWater::Draw`, which
  fills the dynamic vertex buffer with the lifted copy instead of the batch's bytes. At that height the
  decal program applies no tint, so the circle keeps its colour;
* is drawn in two parts. The triangles wholly on land take the circle's own render state (retail's draw
  of them). The triangles with a corner under water take a copy of that state without the depth test
  (`KeptRenderState`): the water ranges write depth, each river body and lake on a plane of its own
  (`water_contour_mesh.cpp`: -192 - body, feature - 191, in 1/256), and the first version, which kept the
  test, lost the circle along a bank whose shore ring lay above the lifted height.

The batch is not changed: the decal list a save writes is retail's (class A). ext.draw_batch leaves a
lifted circle out of its merged decal runs, so the one draw path makes the lift.

**Which decals.** `GeometryBatch::alternateKey` alone does not say "work circle": a building's ground decal
can carry it too (`DecalDescription::_flagB`). A circle is known by its material, the one a
`RadiusDescription` carries, noted when `AddHighlight` uses it (`NoteMaterial`, a table of 16). A circle
that came out of a save is lifted from the first time any circle with its material is added in the session.

## 3. Files
| File | What |
|---|---|
| `src/ext/radius_on_water/radius_on_water_math.h` | the heights and the sort term (pure) |
| `src/ext/radius_on_water/radius_on_water.{h,cpp}` | the material table, `Lifted`, `FillVertices` |
| `src/game/Game/geometry_draw.cpp` | two seams: the sort term, the lifted fill |
| `src/game/Player/tool_base_highlight.cpp` | one seam: `NoteMaterial` in `AddHighlight` |
| `src/ext/draw_batch/draw_batch.cpp` | a lifted circle is not a run's item |
| `tests/unit/ext_radius_on_water_test.cpp` | the row and the rules |

## 4. Limits
* The circle over water is drawn after the water and the Blended items sorted below 0x6000, on the water's
  plane: it does not follow waves, and ext.winter_ice's ice is under it.
* The part over water has no depth test, so it also shows through whatever stands in front of that water
  on screen (a tree on the near bank, the dock itself, a boat). The part on land is hidden by them as in
  retail.
* Where the bank drops steeply the lifted part and the part on land meet at the waterline with a step of
  the surface offset (6 / 256 of a cell).
