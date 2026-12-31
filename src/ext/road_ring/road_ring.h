#pragma once
// ============================================================================
// src/ext/road_ring/road_ring.h -- ext.road_ring (class A, off by default)
// ============================================================================
// NOT RETAIL. docs/extensions/handins/ROADRING.md. The road tool over a building shows a road round the block of
// buildings it belongs to, and one click orders it, as in Anno 117 and Anno 1800's console version. A road dragged
// from or to a building starts or ends beside it. The roads are the ones the player's road tool lays, ordered as
// it orders them.
// ============================================================================

#include <cstdint>

class RoadTool;
namespace Video { class Context; }

namespace Ext {
namespace RoadRing {

// Before DragTool::OnKey reads the keys. True when the mouse is on a building and the ring took them.
bool OnKey(RoadTool& tool, char key);
// True when it drew the ring in place of the road tool's own preview.
bool Draw(const RoadTool& tool, Video::Context* context);
void OnShutdown(RoadTool& tool);
// An end of a dragged road that lies on a building moves to the nearest free cell beside it. Row off: nothing.
void MoveOffBuildings(int32_t& startCell, int32_t& endCell);
void MoveOffBuildings(uint32_t& startCell, uint32_t& endCell);   // the same, as RoadTool::Draw keeps them

}  // namespace RoadRing
}  // namespace Ext
