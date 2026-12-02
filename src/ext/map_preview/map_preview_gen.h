#pragma once
// ============================================================================
// src/ext/map_preview/map_preview_gen.h -- ext.map_preview: the heightmap-only generation entry
// ============================================================================
// NOT RETAIL. docs/extensions/handins/MAPPREVIEW.md. Defined in game/Game/worldgen.cpp, beside the stages it
// runs. Engine side: not in the unit build.
// ============================================================================

#include <cstdint>
#include <vector>

class TerrainGenerator;

namespace Ext {
namespace MapPreview {

// Runs the terrain's height stages (the same ones BuildTerrain runs) for terrain generator `gen`, size row
// `sizeIdx` and `seed`, with no mesh, texture or GPU work and no write to the loading screen's progress.
// True: `out` holds edge*edge heights (edge = 2 * mapSize + 1), row-major, and `edge` is the row length.
// False: nothing could be made (a null generator, a bad size row, an allocation failure); `out` is empty.
// Runs on the preview's worker thread, one picture at a time, and never beside a world build (BuildTerrain
// waits for the worker first) or a change of the pending custom map (the dialog's Ok, Load and Clear wait).
bool GenerateHeights(TerrainGenerator* gen, int sizeIdx, uint32_t seed, std::vector<float>& out, int& edge);

// The worker's busy flag. The dialog sets it when it starts the thread and the thread clears it when it is
// done; WaitForWorker blocks until it is clear, from any thread (a world build on the loader thread, the
// exit in game_main.cpp, the dialog's Ok / Load / Clear). Defined in worldgen.cpp.
void SetWorkerBusy(bool busy);
void WaitForWorker();

}  // namespace MapPreview
}  // namespace Ext
