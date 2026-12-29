#pragma once
// ============================================================================
// src/game/Action/road_cells.h -- which cells carry a road, one byte per cell
// ============================================================================
// NOT RETAIL, the same road mesh by proof (docs/extensions/handins/CACHE_ROAD.md).
//
// Retail (WorldGeometry::RebuildRoadMesh 0x1400af370) reads one byte, MapCell::roadType, of
// every 48-byte cell to find the few that carry a road: 12.6 MB streamed on a 512 map. Index
// holds that byte densely, and counts the road cells of each mesh block, so that a rebuild
// skips the blocks without one.
//
// Pure: standard C++ only (tests/unit/road_cells_test.cpp). road_sidecar.h keeps the one
// Index of the live map in step with its cells.
// ============================================================================
#include <cstddef>
#include <cstdint>
#include <vector>

namespace RoadCells {

constexpr uint8_t kNone = 0xFF;   // MapCell::kNoRoadBatch

struct Index {
    std::vector<uint8_t>  type;    // per cell, row by row: MapCell::roadType
    std::vector<uint16_t> count;   // per block, row by row: its cells whose type is not kNone
    int32_t size   = 0;            // cells per map edge
    int32_t block  = 0;            // cells per block edge (WorldGeometry::_chunkSize)
    int32_t blocks = 0;            // blocks per map edge

    // Can an Index stand for this map? Whole blocks only: retail's loop runs past the edge of a
    // map that is not a multiple of the block, and reads other rows there.
    static bool Fits(int32_t size, int32_t block) {
        return size > 0 && block > 0 && block < 256 && size % block == 0;
    }

    // Every cell without a road. Fits(size, block) must hold.
    void Reset(int32_t mapSize, int32_t blockSize);
    // MapCell::roadType of `cell` is now `roadType`.
    void Set(int32_t cell, uint8_t roadType);
    // No road in the block that holds column x, row y.
    bool BlockEmpty(int32_t x, int32_t y) const {
        return count[static_cast<size_t>(y / block) * static_cast<size_t>(blocks) + static_cast<size_t>(x / block)] ==
               0;
    }
};

}  // namespace RoadCells
