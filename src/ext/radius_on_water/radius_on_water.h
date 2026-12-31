#pragma once
// ============================================================================
// src/ext/radius_on_water/radius_on_water.h -- ext.radius_on_water (class A, live, default ON)
// ============================================================================
// NOT RETAIL (docs/extensions/handins/RADIUSONWATER.md). Retail's work circle (the terrain decal
// RadiusDescription::AddHighlight 0x140055430 makes) lies on the ground, and under water on the bed: the
// water is drawn over it and hides it wherever the bed is deep, so a fishing dock placed over open water
// shows no circle at all. With the row on, the circle is drawn after the water, and each of its vertices
// that is under water is drawn at the water's surface.
//
// Nothing of the decal is changed: the lift is made on the copy that goes to the dynamic vertex buffer
// (WorldGeometry::Draw), so the decal list a save writes is retail's. A circle is known by its material: the
// one a RadiusDescription carries, noted when AddHighlight uses it.
// ============================================================================

#include <cstdint>

struct GeometryBatch;
struct TerrainVertex;
namespace Graphics { class MaterialInstance; }
namespace Video { class Context; }

namespace Ext {
namespace RadiusOnWater {

// RadiusDescription::AddHighlight (EXT SEAM): the material is a work circle's. Main thread.
void NoteMaterial(const Graphics::MaterialInstance* material);

// WorldGeometry::AddDrawItems (EXT SEAM), when it emits a lifted circle: the water mesh's vertices
// (WorldGeometry::_contourVertices). The surface the circles are lifted to is just above the mesh's
// highest plane (SurfaceFor); the mesh is read again only when its block or its count changes. Any gather
// thread (locked).
void NoteWater(const TerrainVertex* vertices, int32_t count);

// True when the row is on and the decal is a work circle. Read by WorldGeometry::AddDrawItems (the sort
// term), WorldGeometry::Draw (the lifted copy) and ext.draw_batch (a circle is not merged into a run).
bool Lifted(const GeometryBatch& batch);

// WorldGeometry::Draw (EXT SEAM), in place of its indexed draw of a lifted circle: the batch's vertices
// with each one under the surface lifted to it, in two draws. The triangles above the surface with the state
// bound (retail's draw of them); the triangles with a corner under it without the depth test, so the
// water's own depth planes do not cut the circle. The bound state is put back.
void Draw(Video::Context& context, const GeometryBatch& batch);

}  // namespace RadiusOnWater
}  // namespace Ext
