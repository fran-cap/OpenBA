# SITEHIGHLIGHT hand-in

`ext.site_highlight`, class A, off by default: the thin gold line of the game's own highlight round everything that is being built, and a very faint gold on its tiles, seen through the trees until it is finished. A building site in a forest is hard to find again without it.

## 1. What is marked
* Everything with a site: houses, workshops, bridges, pastures (`BuildComponent`), and what is only cleared, fields, orchards and stockpiles (`ClearAreaComponent`), while its state is ClearSite, GatherMaterials or Construct. A paused site is marked too. A field's own clearing in autumn (Reclear) is not.
* Roads that are ordered and not built yet (`Map::pendingRoadCells`).
* Not marked: a tree or a stone the removal tools have marked. Its marker has a `ClearAreaComponent` as well, but no `ToolbarDescription`, which every field and stockpile has.

The sites are read (`src/ext/town_sites.h`) from `CitizenBehavior::entitiesByTemplate` and `buildComponents`. Reading looks at every building of the town, so the list is kept: it is read again when the number of buildings changes, when one of the sites is no longer in the entity list, and every quarter of a second (`town_look.h`). Whether a kept site is still being built is asked in each frame. In the stress town with 351 buildings that is 12 to 15 microseconds a frame. Nothing is saved or read by the simulation.

## 2. How it is drawn
The game's highlight (`HighlightComponent`) cannot do it: whatever stands in front hides it, an ordered road has none, and it is the sign of a selected building. So the line is drawn like it, in its colour (`fccc4c`) and its width (2 pixels at every resolution), round the tiles, with the material of the placement squares (`Terrain/Selection.rsc`), which has no depth test. The line is at a third of the highlight's strength, since it is always there, and the tiles are hardly tinted. A side two sites share is drawn once, and the strips end at their corners: a see-through line would show brighter where they overlap. A site outside the view is left out, and so is an ordered road, in blocks of 8 x 8 tiles: whether a side is one of the road's ends is asked of the whole road, so the edge of the view draws no line.

`SiteHighlight::Draw` runs in `GameUpdateLoop::Draw` step 11, over the scene and under the player's tool, and at the same place in `ext.render_pipe`, which records it for its replayed frames. It is given the camera the frame is drawn with: under `ext.render_pipe` that is the packet's, for the game's own may be a frame ahead. The recorder takes the vertices from `SiteHighlight::OpenVertices()`: reading some thousands of them back out of the graphics card's stream buffer took 2.6 ms a frame.

## 3. Files and seams
| place | role |
|---|---|
| `src/ext/site_highlight/site_shape.h` | the lines and their corners (pure, `tests/unit/ext_site_highlight_test.cpp`) |
| `src/ext/site_highlight/site_highlight.h/.cpp` | what is in view, the triangles, the draw |
| `src/ext/town_sites.h/.cpp`, `town_look.h` | what is being built |
| `src/ext/tile_ground.h` | the ground's height at a tile corner, taken out of `ext.show_grid`, which uses it now |
| `tools/ext_icons/sitehighlight.py` | the row's icon |

Seams: `gameupdateloop.cpp` (`Draw`), `render_pipe.cpp` and `ui_layer.cpp`. Row off: `Draw` returns at once. No game content is in the tree.

## 4. Looked at
In a game (Linux release build, Vulkan, 1920 x 1080 and 2560 x 1440, scripted input, screenshots): fields, orchards, a stockpile, a paused field, buildings and ordered roads, in open ground and in forest, near and far, with a tool in the hand, and until they were finished; no flicker at rest; marked trees stay unmarked.

With 2500 ordered road tiles and five sites in view (i5-10400F, `Draw`, the average of 200 frames): 187 microseconds with the roads out of view, 426 with 709 of the tiles in view (no other site), and 1155 when every road is drawn wherever it is. Without an ordered road it was 43. Under `ext.render_pipe`, at 100x speed with the camera moving, the packet's camera was not the live one in 131 to 150 of 300 frames.

**Not looked at:** tunnels; a town with hundreds of buildings being built at once; Windows, macOS, Android and touch controls; DirectX 11 and Metal; the Windows gate and the resave check (the maintainer's).
