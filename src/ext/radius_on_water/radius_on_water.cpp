// ============================================================================
// src/ext/radius_on_water/radius_on_water.cpp -- ext.radius_on_water
// ============================================================================
// NOT RETAIL. The rules are in radius_on_water.h, the pure parts in radius_on_water_math.h.
// ============================================================================

#include "ext/radius_on_water/radius_on_water.h"
#include "ext/radius_on_water/radius_on_water_math.h"
#include "ext/kept_render_state.h"
#include "ext/registry.h"

#include "Game/WorldGeometryElements.h"   // GeometryBatch, GeometryBatchVertex
#include "video/Context.h"
#include "video/RenderState.h"

#include <atomic>
#include <cstring>
#include <mutex>

namespace Ext {
namespace RadiusOnWater {

namespace {

// The work circles' materials. A template set has one or two (vanilla: one); a material past the table
// is not lifted and its circle draws as retail's. Written by the main thread (NoteMaterial), read by the
// thread that draws (ext.render_pipe's render thread): each slot is written once, null until then.
constexpr int kMaxMaterials = 16;
std::atomic<const Graphics::MaterialInstance*> g_materials[kMaxMaterials];

// The surface this map's circles are lifted to (SurfaceFor of the water mesh's highest plane). Written by
// the main thread (NoteWater, from AddDrawItems), read by the thread that draws.
std::atomic<int16_t> g_surface{kSurfaceRaw};
// The water mesh NoteWater last read: its vertex block and count. Under g_waterLock: AddDrawItems runs once
// per draw group, and ext.gather_threads runs the groups on threads of their own.
std::mutex g_waterLock;
const TerrainVertex* g_waterData = nullptr;
int32_t g_waterCount = -1;

bool Known(const Graphics::MaterialInstance* material) {
    for (const auto& slot : g_materials) {
        const Graphics::MaterialInstance* const m = slot.load(std::memory_order_relaxed);
        if (m == nullptr) return false;
        if (m == material) return true;
    }
    return false;
}

// The circle's own state without the depth test, for the triangles over water: the water's ranges write
// depth on planes of their own (one per river body and per lake, a few 1/256 apart), and a circle at the
// surface would be cut wherever it meets one. Made once per source state on the drawing thread
// and made again after a video restart (kept_render_state.h).
const Video::RenderState* OverWaterState(const Video::RenderState* source) {
    static KeptRenderState s_state;
    return s_state.For(source, [](Video::RenderState& ours, const Video::RenderState& from) {
        Video::RenderState::Depth depth = from._depth;
        depth.test = false;
        depth.write = false;
        ours.Initialize(from._alphaBlend, depth, from._stencil, from._cullMode, from._fillMode,
                        from._scissorEnable);
    });
}

// The batch's vertices, each submerged one at the water's surface with a level normal, to the dynamic
// vertex buffer (written, never read).
void FillVertices(uint8_t* out, const GeometryBatch& batch, int16_t surface) {
    const GeometryBatchVertex* const in = batch.vertices._data;
    const int32_t count = batch.vertices._size;
    for (int32_t i = 0; i < count; ++i) {
        GeometryBatchVertex v = in[i];
        if (Submerged(v.position[2], surface)) {
            v.position[2] = DrawnHeight(v.position[2], surface);
            v.normal[0] = kUpNormal[0];
            v.normal[1] = kUpNormal[1];
            v.normal[2] = kUpNormal[2];
        }
        std::memcpy(out + static_cast<size_t>(i) * sizeof(GeometryBatchVertex), &v, sizeof(GeometryBatchVertex));
    }
}

// A triangle with a corner under the surface is drawn over the water.
bool OverWater(const GeometryBatch& batch, const uint16_t* tri, int16_t surface) {
    const GeometryBatchVertex* const v = batch.vertices._data;
    return Submerged(v[tri[0]].position[2], surface) || Submerged(v[tri[1]].position[2], surface) ||
           Submerged(v[tri[2]].position[2], surface);
}

// One indexed draw of the batch's lifted vertices and the triangles of one side (`overWater`).
void DrawSide(Video::Context& context, const GeometryBatch& batch, int16_t surface, bool overWater,
              int32_t indexCount) {
    if (indexCount <= 0) return;
    const int32_t vertCount = batch.vertices._size;
    if (!context.BeginIndexedVertices(vertCount, static_cast<int32_t>(sizeof(GeometryBatchVertex)), indexCount)) {
        return;
    }
    FillVertices(context._dynamicVertexCursor, batch, surface);
    context._dynamicVertexCursor += static_cast<size_t>(vertCount) * static_cast<size_t>(context._dynamicVertexStride);
    const uint16_t* const indices = batch.indices._data;
    const int32_t total = batch.indices._size;
    uint16_t* out = context._dynamicIndexCursor;
    for (int32_t i = 0; i + 2 < total; i += 3) {
        if (OverWater(batch, indices + i, surface) != overWater) continue;
        out[0] = indices[i];
        out[1] = indices[i + 1];
        out[2] = indices[i + 2];
        out += 3;
    }
    context._dynamicIndexCursor = out;
    context.EndIndexedVertices(0);
}

}  // namespace

void NoteMaterial(const Graphics::MaterialInstance* material) {
    if (material == nullptr) return;
    for (auto& slot : g_materials) {
        const Graphics::MaterialInstance* const m = slot.load(std::memory_order_relaxed);
        if (m == material) return;
        if (m == nullptr) {
            slot.store(material, std::memory_order_relaxed);
            return;
        }
    }
}

void NoteWater(const TerrainVertex* vertices, int32_t count) {
    const std::lock_guard<std::mutex> lock(g_waterLock);
    if (vertices == g_waterData && count == g_waterCount) return;
    g_waterData = vertices;
    g_waterCount = count;
    int16_t highest = kWaterRaw;
    for (int32_t i = 0; i < count; ++i) {
        if (vertices[i].position[2] > highest) highest = vertices[i].position[2];
    }
    g_surface.store(SurfaceFor(highest), std::memory_order_relaxed);
}

bool Lifted(const GeometryBatch& batch) {
    if (!Ext().radius_on_water) return false;
    if (!batch.alternateKey) return false;   // AddHighlight's circles carry it (retail: sort term 3)
    return Known(batch.material);
}

void Draw(Video::Context& context, const GeometryBatch& batch) {
    const uint16_t* const indices = batch.indices._data;
    const int32_t total = batch.indices._size;
    if (indices == nullptr || batch.vertices._data == nullptr) return;
    const int16_t surface = g_surface.load(std::memory_order_relaxed);
    int32_t waterCount = 0;
    int32_t landCount = 0;
    for (int32_t i = 0; i + 2 < total; i += 3) {
        if (OverWater(batch, indices + i, surface)) {
            waterCount += 3;
        } else {
            landCount += 3;
        }
    }

    // On land: the circle's own state, retail's draw of those triangles.
    DrawSide(context, batch, surface, false, landCount);
    if (waterCount <= 0) return;

    // Over water: without the depth test, then the circle's state back for the items after it.
    const Video::RenderState* const source = context._renderState;
    const Video::RenderState* const over = source != nullptr ? OverWaterState(source) : nullptr;
    if (over != nullptr) {
        context._dirty |= RtVideo::kDirtyRenderState;
        context._renderState = over;
    }
    DrawSide(context, batch, surface, true, waterCount);
    if (over != nullptr) {
        context._dirty |= RtVideo::kDirtyRenderState;
        context._renderState = source;
    }
}

}  // namespace RadiusOnWater
}  // namespace Ext
