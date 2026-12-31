#pragma once
// ============================================================================
// src/ext/radius_on_water/radius_on_water_math.h -- ext.radius_on_water's rules (pure, unit tested)
// ============================================================================
// NOT RETAIL (docs/extensions/handins/RADIUSONWATER.md). Where a work circle's vertex is drawn and where its
// draw item sorts. Standard C++ only: tests/unit/ext_radius_on_water_test.cpp includes this alone.
// ============================================================================

#include <cstdint>

namespace Ext {
namespace RadiusOnWater {

// The heightmap's units are 1/256. A terrain corner at or below -0.75 is under water (the water mesh
// builder's test), and the decal programs' underwater tint is 0 at -0.75 and 1 at -2.25.
constexpr int16_t kWaterRaw = -192;

// The lowest height the circle is lifted to: just above the -0.75 waterline, so the circle keeps its own
// colour (no underwater tint).
constexpr int16_t kSurfaceRaw = kWaterRaw + 6;

// The water is not one plane: each river body and each lake has its own (water_contour_mesh.cpp: -192 - body
// and feature - 191), so a lake's plane can lie above kSurfaceRaw, and above a strip of bank that looks dry
// (the water is clear over a bed above -0.75) but is behind the water's depth. The surface the circle is
// lifted to is therefore just above the highest plane the map's water mesh has. Never above the ground
// level 0.
constexpr int16_t SurfaceFor(int16_t highestWaterPlane) {
    const int above = static_cast<int>(highestWaterPlane) + 2;
    if (above <= kSurfaceRaw) return kSurfaceRaw;
    if (above >= 0) return 0;
    return static_cast<int16_t>(above);
}

// The circle's first sort term (RendererDrawItem::_flags; retail's is 3). Above every water range
// (0x3900 | index rivers, 0x4000 | index lakes), so the circle is drawn after the water instead of into the
// frame the water covers; below ext.better_water's shore strip (0x5fff), which lies along the banks with
// the water's depth-writing state and would cut a circle drawn after it.
constexpr uint16_t kSortKey = 0x5ffe;

// True for a vertex under the surface: it is lifted.
constexpr bool Submerged(int16_t heightRaw, int16_t surfaceRaw) {
    return heightRaw < surfaceRaw;
}

// The height the vertex is drawn at: its own above the surface, the surface under it.
constexpr int16_t DrawnHeight(int16_t heightRaw, int16_t surfaceRaw) {
    return Submerged(heightRaw, surfaceRaw) ? surfaceRaw : heightRaw;
}

// The terrain normal bytes ((n + 1) * 127.5 per component) of a level surface: straight up.
constexpr uint8_t kUpNormal[3] = { 127, 127, 255 };

}  // namespace RadiusOnWater
}  // namespace Ext
