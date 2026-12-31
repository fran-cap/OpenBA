# ROADRING hand-in

`ext.road_ring`, class A, off by default: a road round a building, or round a group of them, with one click. The idea is Anno's.

## 1. What it does
* **The road tool over a building** shows a road round the whole block the building belongs to, with the road tool's own cost bar. A click orders it. Cells that cannot take a road are red and are left out; when none can, all are red and the bar says so. A cell that has a road as good or better stays as it is; when the whole ring is there, nothing is shown.
* **A road dragged from or to a building** starts or ends on the nearest free cell beside it. The way between is the game's own.
* **A press on a building and a drag away from it** pulls a road out of it, from its cell nearest to the ground under the mouse (on a roof that ground can be behind the building); letting go on the same building is the click.

It works with every road tool, a mod's too. Before, the road tool showed one red square over a building and a click did nothing but the error sound. That is why the row is off by default: the click has a meaning now.

## 2. The rules
* Buildings, sites, fields, orchards, stockpiles and pastures count, and belong together when they touch by a side or by a corner.
* The ring is closed, with its corners. A yard the block closes off on all sides gets no road.
* Bridges and tunnels are roads, not buildings: no ring goes round them, and one in a ring's way is passed over in silence.
* A block of more than 40,000 cells gives no ring: the road tool shows its red square as before.

## 3. How it is ordered
`LayRoad` (`src/ext/road_ring/lay_road.cpp`) does the steps of `RoadTool::CalcPath` for one cell, with `Map::PlaceRoadCell`, so the orders are those of a road drawn by hand. Nothing in the simulation reads the row. The check of a cell is `RoadFits`: slopes and water are red here where the road tool shows them red. A tutorial step that takes the tools away stops it too.

What the draw reads is never destroyed: the render thread may still draw while statics go at exit.

## 4. Files and seams
| place | role |
|---|---|
| `src/ext/road_ring/ring.h` | the block, the ring, the cell beside (pure, `tests/unit/ext_road_ring_test.cpp`) |
| `src/ext/road_ring/road_ring.h/.cpp` | the ring under the mouse, its bar, the click |
| `src/ext/road_ring/lay_road.h/.cpp`, `src/ext/road_ring/under_mouse.h/.cpp` | one road cell ordered; the building under the mouse |
| `tools/ext_icons/roadring.py` | the row's icon |

Seams: `roadtool.cpp` (`OnKey`, `CalcCost`, `Draw`, `Shutdown`, which is empty in retail), `roadtool_calcpath.cpp` (`CalcPath`, the ends of a drag). Row off: each returns at once and the retail lines run. No game content is in the tree.

## 5. Looked at
In a game (Linux release build, Vulkan, scripted input, screenshots): the ring on hover and one click, a block of two buildings, a corner on ground that is too steep, a house near water, roads already there, drags from, to and between buildings, a bridge, the row off. Roads pulled out of the roofs of seven buildings: each started on the building, also where the ground under the mouse was up to three tiles behind it. With a test build that forces them: a ring with no usable tile, and no ring at all.

**Not looked at:** tunnels; Windows, macOS, Android and touch controls; DirectX 11 and Metal; the Windows gate and the resave check (the maintainer's).
