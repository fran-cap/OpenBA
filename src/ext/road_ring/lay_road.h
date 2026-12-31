#pragma once
// ============================================================================
// src/ext/road_ring/lay_road.h -- ordering a road tile by tile, as the game's road tool does (NOT RETAIL)
// ============================================================================

class ComponentDescription;
struct MapCell;

namespace Ext {

// A road may lie on the cell: ground the road tool takes, and no building on it.
bool RoadFits(const MapCell& cell);
// Orders the road `road` is the template of on a map cell (RoadTool::CalcPath's steps, 0x140104d30). False when
// the cell has one as good already. After the last cell the caller has the road mesh built again
// (WorldGeometry::RebuildRoadMesh).
bool LayRoad(const ComponentDescription& road, int cell);

}  // namespace Ext
