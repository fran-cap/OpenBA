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
// Main thread only, and never while a world is being built.
bool GenerateHeights(TerrainGenerator* gen, int sizeIdx, uint32_t seed, std::vector<float>& out, int& edge);

}  // namespace MapPreview
}  // namespace Ext
