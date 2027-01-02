#pragma once
// ============================================================================
// src/engine/graphics/steady_tick.h -- [NON-RETAIL fast path, IDENTICAL results]
// ============================================================================
// The animation tick of a model that plays one pooled looping clip and nothing else, which is
// what a citizen's model does on almost every tick. `ModelComponent::Tick` (0x140124960) asks
// `Classify` on the live fields; `Term::Steady` means that the whole chain
//
//   MeshInstance::Update (0x180100820) -> AnimationState::Update (0x1800fdb20)
//   -> Geometry::UpdateAttached (0x1800a4020), then MeshInstance::IsAnimating (0x1800ff7d0)
//
// changes exactly one value, the layer's `_time`, and `Advance` writes that value.
//
// THE PROOF, every store of the chain in order (the named term is what it rests on):
//   MeshInstance::Update
//     the identity table and its guard    only ever handed to AnimationState::Update, which touches
//                                         it in UpdateNodes alone; the next full Update fills it
//   AnimationState::Update
//     rootOffsetOut = +0, +0, +0          already those bits                       (RootOffset)
//     _layers[0]._restarted = true        already true                             (NotRestarted)
//     _instanced = true                   already true (Layers, NotPooled pick     (NotInstanced)
//                                         this arm: CopyInstancedToUnique, UpdateRootOnly and
//                                         UpdateNodes are all in the other one)
//     interp[i]._previous = _current      only for a zero delta                    (ZeroTime)
//     ApplyEvents                         only for a clip with events              (Events)
//     _time = _time + delta               the delta VERBATIM: the `_speed == 1.0f` (Speed)
//                                         arm never goes through seconds
//     _time -= duration while >=          the same loop, in `NextTime`             (NotLooping)
//     _time += offsetTicks                0.0f / _secondsPerTick == 0 ticks        (LoopFrame)
//     _fadeRemaining, the layer removal   only when `_fadeLength > 0`              (Fade)
//   it returns true (Layers), so UpdateHierarchy does not run
//   Geometry::UpdateAttached, the loop over `_attached`: both empty                (Attached)
//   IsAnimating: one layer, a looping clip -> true, so the tick leaves `_flags` alone.
//
// A zero or negative duration (Duration) goes to the full path: retail's loop never ends on it
// and the fast path must not be what hangs. The pose and the root-motion offset of such a model
// come from the AnimationManager's pool, which GameUpdateLoop::Update advances on every
// iteration before the entity walk; neither reads this layer's `_time`.
//
// The process-wide counters of the two summaries (g_miUpdate, g_animStateLayers) do not count a
// steady tick. Nothing but those summary lines reads them.
//
// Checked at COMPPROF=4 by the `SteadyTick` shadow (modelcomponent.cpp) and on the host by
// tests/unit/steady_tick_test.cpp, which also drives every term.
// ============================================================================
#include <cstdint>
#include <cstring>

#include "graphics/Animation.h"
#include "graphics/AnimationGroup.h"
#include "graphics/AnimationState.h"
#include "graphics/Mesh.h"

namespace Graphics {
namespace SteadyTick {

// false: every model takes the full path, the tick exactly as it was before this header.
static constexpr bool kSteadyTick = true;

// The first term of the predicate that does not hold; Steady when all of them do.
enum class Term : int32_t {
    Steady,
    ZeroTime,       // the zero-delta snapshot of every node pose
    Attached,       // children to place and tick
    Layers,         // nothing playing, or a blend between layers
    NotPooled,      // the layer samples its clip itself
    NotInstanced,   // pooled, but the pooled pose is not in use yet
    RootOffset,     // the instance's own root offset is not +0 yet
    Speed,         // the delta goes through seconds
    Fade,           // a fade is running
    NotRestarted,   // the first tick of a clip
    NotLooping,     // the clock clamps and the model stops animating
    LoopFrame,      // the wrap adds a restart offset
    Events,         // the clip fires events
    Duration,       // no positive length to wrap by
    Count
};

inline Term ClassifyState(const AnimationState& state, const Math::Vector3& rootOffset) {
    if (state._layers._size != 1) return Term::Layers;
    const AnimationState::Layer& layer = state._layers._data[0];
    if (layer._handle < 0) return Term::NotPooled;
    if (!state._instanced) return Term::NotInstanced;
    // The bits, not the value: Update stores +0.0f over a -0.0f.
    uint32_t rootBits[3];
    static_assert(sizeof(rootBits) == sizeof(rootOffset));
    std::memcpy(rootBits, &rootOffset, sizeof(rootBits));
    if ((rootBits[0] | rootBits[1] | rootBits[2]) != 0) return Term::RootOffset;

    if (!(layer._speed == 1.0f)) return Term::Speed;   // a NaN is not 1 either
    if (layer._fadeLength._ticks > 0) return Term::Fade;
    if (!layer._restarted) return Term::NotRestarted;

    const Animation& clip = layer._group->GetAnimation(layer._clipIndex);
    if (!clip._looping) return Term::NotLooping;
    if (clip._loopFrame != 0) return Term::LoopFrame;
    if (clip._events._size > 0) return Term::Events;
    if (clip._duration <= 0) return Term::Duration;
    return Term::Steady;
}

inline Term Classify(const MeshInstance& mesh, int64_t deltaTicks) {
    if (deltaTicks == 0) return Term::ZeroTime;
    if (mesh._attached._size > 0) return Term::Attached;
    return ClassifyState(mesh._animation, mesh._rootAnimationOffset);
}

// The layer's clock after the tick: AnimationState::Update's sum and its subtract loop.
inline int64_t NextTime(int64_t time, int64_t deltaTicks, int64_t duration) {
    int64_t newTime = deltaTicks + time;
    while (newTime >= duration) {
        newTime -= duration;
    }
    return newTime;
}

// The tick of a state `ClassifyState` called steady.
inline void Advance(AnimationState& state, int64_t deltaTicks) {
    AnimationState::Layer& layer = state._layers._data[0];
    const int64_t duration = layer._group->GetAnimation(layer._clipIndex)._duration;
    layer._time._ticks = NextTime(layer._time._ticks, deltaTicks, duration);
}

}  // namespace SteadyTick
}  // namespace Graphics
