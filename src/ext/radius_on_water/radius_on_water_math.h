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

// The height a submerged vertex of the circle is drawn at: just above the water, so the circle keeps its
// own colour (no underwater tint) and does not lie in the water's plane.
constexpr int16_t kSurfaceRaw = kWaterRaw + 6;

// The circle's first sort term (RendererDrawItem::_flags; retail's is 3). Above every water range
// (0x3900 | index rivers, 0x4000 | index lakes) and ext.better_water's shore strip (0x5fff), so the circle
// is drawn after the water instead of into the frame the water covers.
constexpr uint16_t kSortKey = 0x6000;

// True for a vertex the water would cover.
constexpr bool Submerged(int16_t heightRaw) {
    return heightRaw < kSurfaceRaw;
}

// The height the vertex is drawn at: its own on land, the surface over water.
constexpr int16_t DrawnHeight(int16_t heightRaw) {
    return Submerged(heightRaw) ? kSurfaceRaw : heightRaw;
}

// The terrain normal bytes ((n + 1) * 127.5 per component) of a level surface: straight up.
constexpr uint8_t kUpNormal[3] = { 127, 127, 255 };

}  // namespace RadiusOnWater
}  // namespace Ext
