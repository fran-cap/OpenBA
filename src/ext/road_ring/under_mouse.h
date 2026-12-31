#pragma once
// ============================================================================
// src/ext/road_ring/under_mouse.h -- what the game would select under the mouse (NOT RETAIL)
// ============================================================================

class ComponentEntity;

namespace Ext {

// The entity a click would select, picked as EditTool::OnKey picks it: the nearest picking mesh in front of the
// ground, else what the cell under the mouse holds. A pasture's fence and a bridge give their piece. Null for
// bare ground, a road, or a mouse beside the map.
ComponentEntity* EntityUnderMouse();

}  // namespace Ext
