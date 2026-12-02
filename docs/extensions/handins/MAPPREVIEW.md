# MAPPREVIEW hand-in

`ext.map_preview`: the New Game dialog gets a panel with a picture of the terrain the chosen terrain type, size and seed would build, and Previous seed and Next seed buttons beside the seed box. One class A toggle, on by default, no serialized state, no lock, takes effect the next time the dialog opens.

**Status (2026-12-02): written, built (perf flavour, scan PC), unit-run (2589 tests, 0 failures, 17 skipped) and looked at in a game (2026-12-02).** Based on `main` fc7570561. Looked at in game on Windows (MinGW build): the panel beside the table, Previous and Next beside the seed box with tool tips, the picture following the choices while the dialog stays usable, the spinner, the cache, a picked custom map (picture and caption, and Ok builds from the map), Clear. Linux, macOS, Android and the other graphics backends were not tried. The Windows gate and the resave gate were not run.

## 1. What it does

With the row on, the dialog in use (the game's, or a mod's such as MegaMod's) gets one panel beside the table, on its right (one more item of the dialog's layout, so the dialog grows wider, not taller; when the table is not an item of a layout the panel goes at the end of the ribbon that holds the description box): a title, a 160 x 160 picture, a caption, and four buttons. The dialog's own drop-down boxes (terrain, size, climate, disasters, starting condition), seed box and buttons are not changed or replaced.

- The picture follows the dialog's choices on its own: the terrain type, size, seed and a picked custom map. A moment (150 ms) after they stop changing, it is made on a second thread, so the dialog stays usable; the caption shows a spinner (`Generating /`) meanwhile and the previous picture stays. A finished picture is kept for the game session (up to 48), so going back to a terrain, size and seed already seen is instant. **Previous seed** and **Next seed** are added to the dialog's seed row (the ribbon that holds the seed box; in the panel if the box is not in a ribbon) and move the seed box by one, wrapping at 0 and 999,999,999. The dialog's own random seed button is the way to a random seed.
- The caption is one fact a line: `Seed N` (a picked custom map's name replaces it), `Water: P%`, `Mountains: P%` and `Flat land: P%`; the three shares add up to 100 (mountains include the slopes up to them: neither can be built on). While a picture is made the facts' lines show dashes, so the panel does not change height. Or `Preview not available` when the terrain type has no readable generator or nothing could be made, or `Generating /` (a spinner) while it is made.
- The last picture is kept by its key (terrain, size, seed, the picked custom map, river channel on or off); pressing a button for the same key does no new work.
- A picked Custom map is used as the terrain (its size and heights), because the preview calls the same height stage the world does.

## 2. How the picture is made

`Ext::MapPreview::GenerateHeights` (declared in `map_preview_gen.h`, defined in `worldgen.cpp` beside the stages) does what `WorldGeometry::BuildTerrain` does up to the height pipeline and no further: a heightfield record with the seeded random, the terrain generator and its size row (a picked map's own size replacing the row's, as `BuildTerrain` does), then `wg_HeightmapPipeline_f390`, then it copies the float grid and frees the record. There is no quantizing, no splat texture, no GPU upload and no mesh. While it runs a flag makes `wg_PublishLoadProgress` write nothing, so the loading screen's state is untouched. `map_preview.h` (no engine types) turns the grid into a 224 x 224 image: one sample per pixel, a water color at or below -0.25 (`kWaterLevel` in `custom_maps/bmap.h`), a green to tan ramp above it, then brown darkening to 8 and up (the mountains). Flat land is land below the ramp's middle (about 3.9) whose four neighbors differ by no more than 0.3; mountains are every other land cell (the high ground and the slopes). Both are display choices, not the game's placement rule. There is no legend; the caption gives the shares.

## 3. Seams

| file | change |
|---|---|
| `src/game/Game/worldgen.cpp` | `g_wgPreviewRun` flag, the guard in `wg_PublishLoadProgress`, and `GenerateHeights` |
| `src/game/Dialog/newgamedialog.cpp` | `NewGamePreviewOpened` when the dialog opens, `NewGamePreviewButton` for the two seed buttons (ids 23 and 24; the dialog's own are 0 to 4, Custom maps' 20 and 21; it also waits for a running picture when Ok is pressed), `OnUpdate` override (slot 7) calling `NewGamePreviewUpdate` |
| `src/ext/custom_maps/new_game_map.cpp` | `NewGamePreviewWait` before `SetPending` and `ClearPending` (a picture being made reads the pending map) |
| `src/ext/registry.*`, `CMakeLists.txt`, `src/ext/resources/resources.cpp` | the row, the embedded `Dialog/MapPreview.rsc` |

With the row off no seam runs a line of the extension (each call returns first on `Ext().map_preview`).

## 4. Not done, not known

- **Tests:** `tests/unit/ext_map_preview_test.cpp` (seed steps, key, color ramp, downscale, the water, mountain and flat shares, the middle-half window, the cache, the settle time and the spinner).
- **Generation time is not measured.** It runs on the main thread when a button is pressed, so a large map may stall the dialog for the length of the height stages (the erosion stage is the heavy one). If that is too long, the next step is a worker thread with a "Generating..." caption; that needs the check that no stage writes a shared global.
- **Same result as the world is not proven.** The pipeline is the world's, so it should be equal; a test that builds a world and compares its heights to the preview's is still to do (the Banished UX mod does this check itself).
- **Custom maps and the pick:** `ApplyToHeightfield` moves the pending map to the active slot, which the world build wants and the preview must not do (Ok would then build without the pick). `GenerateHeights` turns on `SetPreviewApply` (thread-local, `world_seam.h`) so the same function applies the map and leaves the pending and active slots and the coverage start alone.
- **Thread and global state:** the picture is made on a detached `std::thread` with the same pipeline the loader thread runs. One picture at a time. Two things must not run beside it: the real world build and a change of the pending custom map; Ok and the custom map's Load / Clear wait for it first (`NewGamePreviewWait`). A picture still being made when the dialog closes finishes and is kept. `LoadTime::Stamp` prints timing lines during a preview. The river channel seam is applied, as in the world.
- **The 224 x 224 picture size and the flat land rule** (neighbours within 0.3) are display choices; either is easy to change.
- **Memory of the picture** is freed when a new one is made and when the dialog next opens; a closed dialog keeps the last picture until then (a few tens of KiB).

## The picture shows the middle half

The held heights include the valley's mountain rim, which is not the play area. The picture draws the middle half of them (200 percent: `ZoomWindow`, `Render(..., zoomPercent)`, `WaterShareInWindow`; unit tests `ext_map_preview_zoom_*`) and the water share in the caption is that of the part shown. There is no zoom button: 100 and 150 percent showed a lot of unplayable ground.
