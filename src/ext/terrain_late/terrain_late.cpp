// ============================================================================
// src/ext/terrain_late/terrain_late.cpp -- ext.terrain_late: the Opaque-list move and the late state
// ============================================================================
// NOT RETAIL. docs/extensions/handins/TERRAINLATE.md; the contract is terrain_late.h, the pure rules
// terrain_late_rules.h.
// ============================================================================

// The runtime type headers first, as geometry_draw.cpp has them (Volume.h's `struct Rectangle` before
// anything reaches <windows.h>).
#include "Game/WorldGeometry.h"
#include "graphics/Geometry.h"
#include "graphics/Camera.h"     // Graphics::RendererDrawItem, Graphics::Renderer::_extOpaqueOrder
#include "graphics/Material.h"   // Graphics::MaterialInstance, Graphics::Material
#include "video/Context.h"
#include "video/RenderState.h"
#include "video/VideoProgram.h"

#include "ext/kept_render_state.h"
#include "ext/registry.h"
#include "ext/terrain_late/terrain_late.h"
#include "ext/terrain_late/terrain_late_rules.h"

#include <typeinfo>

namespace Ext {
namespace TerrainLate {

namespace {

using Graphics::RendererDrawItem;

// The terrain pass's render state: the material's Normal-shader program (pass 0, the list the main
// entry draws with) and its state. Null when the material has none.
const Video::RenderState* NormalPassState(const Graphics::MaterialInstance* instance) {
    if (instance == nullptr) return nullptr;
    const Graphics::Material* material = instance->_material.Get();
    if (material == nullptr || material->_passes._size <= 0) return nullptr;
    const Video::VideoProgram* pass0 = material->_passes.GetData()[0].Get();
    if (pass0 == nullptr) return nullptr;
    return pass0->_renderState.Get();
}

bool StateSafe(const Video::RenderState* state) {
    if (state == nullptr) return false;
    PassState s;
    s.depthTest  = state->_depth.test;
    s.depthWrite = state->_depth.write;
    s.depthFunc  = state->_depth.func;
    s.blend      = state->_alphaBlend.enabled;
    return LateSafe(s);
}

// What one OrderOpaque call has already looked up; nothing changes a class or a material during the call.
struct Checked {
    // The geometry classes by type_info address (typeid(*g) is one load through the vtable; a new address
    // pays one type_info compare).
    AnswerMemo<16> worldTypes;
    // The terrain materials' verdicts (a list has one terrain material).
    AnswerMemo<4> safeInstances;
};

bool IsWorldGeometry(const Graphics::Geometry* g, Checked& checked) {
    if (g == nullptr) return false;
    const std::type_info& t = typeid(*g);
    return checked.worldTypes.Get(&t, [&t] { return t == typeid(WorldGeometry); });
}

bool InstanceSafe(const Graphics::MaterialInstance* instance, Checked& checked) {
    return checked.safeInstances.Get(instance, [instance] { return StateSafe(NormalPassState(instance)); });
}

// A terrain chunk or run item: drawn by a WorldGeometry with its terrain material (its water ranges,
// decals and roads use other materials and are never in the Opaque list's terrain run).
bool IsTerrainItem(const RendererDrawItem& item, Checked& checked) {
    if (!IsWorldGeometry(item._geometry, checked)) return false;
    const WorldGeometry* world = static_cast<const WorldGeometry*>(item._geometry);
    return item._instance == world->_terrainMaterial && InstanceSafe(item._instance, checked);
}

// The less-test copy of the terrain's state, made once per source state on the drawing thread (as
// show_grid's GridState) and made again after a video restart (kept_render_state.h).
const Video::RenderState* LateState(const Video::RenderState* source) {
    static KeptRenderState s_late;
    return s_late.For(source, [](Video::RenderState& ours, const Video::RenderState& from) {
        Video::RenderState::Depth depth = from._depth;
        depth.func = LateDepthFunc(depth.func);
        ours.Initialize(from._alphaBlend, depth, from._stencil, from._cullMode, from._fillMode,
                        from._scissorEnable);
    });
}

}  // namespace

void Sync() {
    const bool install = CurrentProfile() != Profile::Faithful;
    ::Graphics::Renderer::_extOpaqueOrder = install ? &OrderOpaque : nullptr;
    ::WorldGeometry::_extTerrainLate      = install ? &Ext().terrain_late : nullptr;
}

void OrderOpaque(RendererDrawItem* items, int32_t count) {
    if (!Ext().terrain_late) return;
    Checked checked;
    MoveMatchingToBack(items, count,
                       [&checked](const RendererDrawItem& item) { return IsTerrainItem(item, checked); });
}

void BindLateState(Video::Context& context, const WorldGeometry& geo) {
    const Video::RenderState* source = NormalPassState(geo._terrainMaterial);
    if (source == nullptr || context._renderState != source || !StateSafe(source)) return;
    const Video::RenderState* late = LateState(source);
    if (late == nullptr) return;
    context._dirty |= RtVideo::kDirtyRenderState;
    context._renderState = late;
}

}  // namespace TerrainLate
}  // namespace Ext
