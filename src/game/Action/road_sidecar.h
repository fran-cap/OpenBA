#pragma once
// ============================================================================
// src/game/Action/road_sidecar.h -- the live map's RoadCells::Index
// ============================================================================
// NOT RETAIL, identical reads (docs/extensions/handins/CACHE_ROAD.md). The road counterpart of
// Game/terrain_sidecar.h, read by WorldGeometry::RebuildRoadMesh.
//
// Sync rules (a stale byte draws a wrong road; the simulation never reads the mirror):
//   * Built on the first read of a cell array, and again when the array's base, its count, the
//     block size or TerrainSidecar::Generation() (every bulk rewrite of the cells) differs.
//   * EVERY single-cell store of MapCell::roadType calls NoteWrite(cell) right after. There are
//     three: Map::PlaceRoadCell (Player/roadtool_calcpath.cpp), Map::RemovePendingRoad
//     (Player/keystone_a_removalcalcpath.cpp), Map::FinishRoadCell (action_pf_roots_road.cpp).
//   * COMPPROF=4 (g_verifyOn): each rebuild compares every byte and every block count with the
//     cells, shadow `RoadSidecar`, expect 0 mismatches.
// MapCell::roadAlpha is not mirrored: it is read from the cell.
// ============================================================================
#include "Action/road_cells.h"

#include <cstdint>

class Map;
struct MapCell;

namespace RoadSidecar {

// The index of map's cells in blocks of `block` cells, built if need be. Null when the map is not
// size * size cells in whole blocks: the caller then reads the cells, as retail does.
const RoadCells::Index* Get(const Map& map, int32_t block);

// Call right AFTER storing cell->roadType.
void NoteWrite(const MapCell* cell);

}  // namespace RoadSidecar
