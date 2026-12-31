#pragma once
// ============================================================================
// src/ext/tile_ground.h -- the ground at the corners of the map's tiles, for what the extensions draw on it
// ============================================================================
// NOT RETAIL. Vertex (vc, vr) is the first corner of tile (vc, vr); a tile is one world unit. The heights are
// read as the game's tile overlay reads them (PlayerTileRender_TerrainCorners_b10e0).
// ============================================================================

#include "Game/WorldGeometry.h"

#include <algorithm>
#include <cstdint>

namespace Ext {

struct TileGround {
    int base;                 // the map's first vertex in the heightmap
    int dim;                  // vertices in a row of it
    const int16_t* heights;
    float origin;             // world x and y of vertex 0

    // `terrain` must have its heights (_heights.data, _heightRowStride > 0).
    explicit TileGround(const WorldGeometry& terrain)
        : base((terrain._gridSize - terrain._mapSize) >> 1),
          dim(terrain._heightRowStride),
          heights(terrain._heights.data),
          origin(static_cast<float>(base) - static_cast<float>(terrain._gridSize >> 1)) {}

    int16_t Raw(int vc, int vr) const {
        const int c = std::min(std::max(base + vc, 0), dim - 1);
        const int r = std::min(std::max(base + vr, 0), dim - 1);
        return heights[static_cast<int64_t>(dim) * r + c];
    }
    float operator()(int vc, int vr) const { return static_cast<float>(Raw(vc, vr)) * (1.0f / 256.0f); }
};

}  // namespace Ext
