// ============================================================================
// tests/unit/steady_tick_test.cpp -- graphics/steady_tick.h against AnimationState::Update
// ============================================================================
// The fast path of a model's animation tick must leave the state exactly as the full
// `AnimationState::Update` (0x1800fdb20) does. That body lives in wave27_lane_gfxbig.cpp, which
// stands on the renderer and cannot join the host build, so this file DEFINES the member with a
// literal copy of it (comments dropped) and `SteadyTick_UpdateCopyIsCurrent` compares the two
// texts between the `[STEADY-PINNED]` markers. Its four callees are recording stand-ins: a steady
// state reaches none of them, and a state that reaches one is not steady.
// ============================================================================
#include "unit.h"
#include "graphics/steady_tick.h"
#include "graphics/Animation.h"
#include "graphics/AnimationGroup.h"
#include "graphics/AnimationManager.h"
#include "graphics/AnimationState.h"
#include "graphics/Mesh.h"
#include "system/Timer.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>

using Graphics::SteadyTick::Term;

namespace {

int g_copyToUniqueCalls = 0;
int g_rootOnlyCalls = 0;
int g_nodesCalls = 0;
int g_eventCalls = 0;

}  // namespace

namespace rtgfxbig {
namespace {

unsigned long long g_animStateLayers = 0;
unsigned long long g_animStateExpired = 0;

inline double SecondsPerTick() {
    return ::System::Timer::_secondsPerTick;
}

}  // namespace
}  // namespace rtgfxbig

namespace Graphics {

void AnimationState::CopyInstancedToUnique(const GraphicsMesh::NodeArray&, const Math::Transform&,
                                           InterpolatedState<Math::Transform>*, int) const {
    ++g_copyToUniqueCalls;
}
void AnimationState::UpdateRootOnly(float, Math::Vector3& rootOffsetOut) {
    ++g_rootOnlyCalls;
    _instanced = false;
    rootOffsetOut.x = 7.0f;
}
void AnimationState::UpdateNodes(float, const GraphicsMesh::NodeArray&, const Math::Transform&,
                                 InterpolatedState<Math::Transform>*, Math::Transform*,
                                 Math::Vector3& rootOffsetOut) {
    ++g_nodesCalls;
    rootOffsetOut.x = 7.0f;
}
void Animation::ApplyEvents(const Math::Transform&, const System::Time&, const System::Time&) const {
    ++g_eventCalls;
}

// [STEADY-PINNED begin]
bool AnimationState::Update(const System::Time& timeRef,
                            const GraphicsMesh::NodeArray& nodes,
                            const Math::Transform& root,
                            InterpolatedState<Math::Transform>* interp,
                            Math::Transform* pose,
                            Math::Vector3& rootOffsetOut, bool rootOnly, bool applyEvents) {
    const int64_t deltaTicks = timeRef._ticks;

    rootOffsetOut.x = 0.0f; rootOffsetOut.y = 0.0f; rootOffsetOut.z = 0.0f;

    if (_layers._size == 0) return false;

    _layers._data[0]._restarted = true;

    const int32_t nodeCount = nodes._size;

    const float dt = static_cast<float>(
        static_cast<double>(deltaTicks) * rtgfxbig::SecondsPerTick());

    const int32_t layerCount = _layers._size;
    Layer* const lastLayer = _layers._data + (layerCount - 1);

    if (layerCount == 1 && lastLayer->_handle >= 0) {
        _instanced = true;
    } else {
        if (_instanced) {
            this->Graphics::AnimationState::CopyInstancedToUnique(
                nodes, root, interp, lastLayer->_handle);
            _instanced = false;
        }
        if (rootOnly) {
            this->Graphics::AnimationState::UpdateRootOnly(dt, rootOffsetOut);
        } else {
            this->Graphics::AnimationState::UpdateNodes(
                dt, nodes, root, interp, pose, rootOffsetOut);
        }
    }

    if (deltaTicks == 0 && nodeCount > 0) {
        for (int32_t i = 0; i < nodeCount; ++i)
            interp[i]._previous = interp[i]._current;
    }

    for (int32_t li = 0; li < _layers._size; ++li) {
        Layer* const L = _layers._data + li;
        ++rtgfxbig::g_animStateLayers;

        const Animation& clip = L->_group->GetAnimation(L->_clipIndex);

        const int64_t duration = clip._duration;

        int64_t advance;
        if (L->_speed == 1.0f) {
            advance = deltaTicks;
        } else {
            const float scaled = L->_speed * dt;
            advance = static_cast<int64_t>(static_cast<double>(scaled) / rtgfxbig::SecondsPerTick());
        }

        int64_t newTime = advance + L->_time._ticks;

        if (applyEvents && li == 0 && clip._events._size > 0) {
            const System::Time to = { newTime };
            clip.Graphics::Animation::ApplyEvents(root, L->_time, to);
        }

        L->_time._ticks = newTime;

        if (clip._looping) {
            if (newTime >= duration) {
                do { newTime -= duration; } while (newTime >= duration);
                L->_time._ticks = newTime;

                float offsetSeconds;
                if (clip._loopFrame == 0) {
                    offsetSeconds = 0.0f;
                } else {
                    const float num = static_cast<float>(clip._loopFrame - clip._startFrame);
                    const float den = static_cast<float>(clip._endFrame  - clip._startFrame);
                    const float rate = static_cast<float>(clip._frameCount);
                    offsetSeconds = ((num / den) * rate) * clip._loopScale;
                }
                const int64_t offsetTicks = static_cast<int64_t>(
                    static_cast<double>(offsetSeconds) / rtgfxbig::SecondsPerTick());
                L->_time._ticks = offsetTicks + newTime;
            }
        } else if (newTime >= duration) {
            L->_time._ticks = duration;
        }

        if (L->_fadeLength._ticks <= 0) continue;

        L->_fadeRemaining._ticks -= static_cast<int64_t>(
            static_cast<double>(dt) / rtgfxbig::SecondsPerTick());
        if (L->_fadeRemaining._ticks > 0) continue;

        ++rtgfxbig::g_animStateExpired;

        const int32_t handle = _layers._data[li]._handle;
        if (handle >= 0) {
            const uint32_t gi = AnimationManager::HandleInstance(handle);
            AnimationManager* const mgr = AnimationManager::_singleton;
            AnimationManager::Instance* const groups =
                mgr != nullptr ? mgr->_instances._data : nullptr;
            if (groups != nullptr) {
                AnimationManager::Instance& g = groups[gi];
                if (--g._refCount == 0) {
                    g._group     = nullptr;
                    g._animIndex = -1;
                    rtcoll::Rt_SetSize_18005aa30(&g._nodes, 0);
                    rtcoll::Rt_SetSize_18005b1e0(&g._states, 0);
                }
            }
        }

        for (int32_t k = li; k + 1 < _layers._size; ++k) {
            Layer* const dst = _layers._data + k;
            if (dst == nullptr) break;
            dst[0] = dst[1];
        }
        --_layers._size;
        --li;
    }

    return true;
}
// [STEADY-PINNED end]

}  // namespace Graphics

namespace {

using Layer = Graphics::AnimationState::Layer;
using NodeState = Graphics::InterpolatedState<Math::Transform>;

constexpr int kNodes = 3;

// One AnimationState on a two-clip group, in the steady state: one pooled looping layer whose
// first tick is behind it. The records the state points at are zeroed memory with the fields
// Update reads filled in (the real classes' vtables and destructors are not needed).
struct Rig {
    alignas(8) unsigned char clipMem[2 * sizeof(Graphics::Animation)];
    alignas(8) unsigned char groupMem[sizeof(Graphics::AnimationGroup)];
    alignas(8) unsigned char layerMem[2 * sizeof(Layer)];
    alignas(8) unsigned char nodeMem[sizeof(Graphics::GraphicsMesh::NodeArray)];
    Graphics::Animation* clips;
    Graphics::AnimationGroup* group;
    Layer* layers;
    Graphics::GraphicsMesh::NodeArray* nodes;
    Graphics::AnimationState state;
    Math::Vector3 rootOffset;
    NodeState interp[kNodes];

    Rig() {
        std::memset(clipMem, 0, sizeof(clipMem));
        std::memset(groupMem, 0, sizeof(groupMem));
        std::memset(layerMem, 0, sizeof(layerMem));
        std::memset(nodeMem, 0, sizeof(nodeMem));
        clips  = reinterpret_cast<Graphics::Animation*>(clipMem);          // LEFT: zeroed records
        group  = reinterpret_cast<Graphics::AnimationGroup*>(groupMem);    // LEFT: zeroed record
        layers = reinterpret_cast<Layer*>(layerMem);                       // LEFT: zeroed records
        nodes  = reinterpret_cast<Graphics::GraphicsMesh::NodeArray*>(nodeMem);   // LEFT: zeroed array
        group->_clips._data = clips;
        group->_clips._size = 2;
        nodes->_size = kNodes;
        for (int i = 0; i < 2; ++i) {
            clips[i]._looping    = true;
            clips[i]._duration   = 1000;
            clips[i]._endFrame   = 30;
            clips[i]._frameCount = 30;
            clips[i]._loopScale  = 0.001f;
            layers[i]._group     = group;
            layers[i]._clipIndex = i;
            layers[i]._handle    = 0x100 + i;
            layers[i]._speed     = 1.0f;
            layers[i]._restarted = true;
        }
        state._instanced = true;
        state._layers._data = layers;
        state._layers._size = 1;
        rootOffset.x = 0.0f;
        rootOffset.y = 0.0f;
        rootOffset.z = 0.0f;
        for (int i = 0; i < kNodes; ++i) {
            interp[i]._current.translation.x  = 10.0f + static_cast<float>(i);
            interp[i]._previous.translation.x = 20.0f + static_cast<float>(i);
        }
    }
    ~Rig() {
        state._layers._data = nullptr;   // the rig's own memory
        state._layers._size = 0;
    }
    Rig(const Rig&) = delete;
    Rig& operator=(const Rig&) = delete;

    Term Classify() const { return Graphics::SteadyTick::ClassifyState(state, rootOffset); }

    // The full tick, with MeshInstance::Update's arguments.
    bool Full(int64_t deltaTicks, bool rootOnly) {
        const System::Time delta = {deltaTicks};
        const Math::Transform root;
        Math::Transform pose[48];
        return state.Update(delta, *nodes, root, interp, pose, rootOffset, rootOnly, true);
    }
    void SetClock(int64_t time, int64_t duration) {
        layers[0]._time._ticks = time;
        clips[0]._duration = duration;
    }
};

int StandInCalls() {
    return g_copyToUniqueCalls + g_rootOnlyCalls + g_nodesCalls + g_eventCalls;
}

// Every byte either path can reach.
bool SameResult(const Rig& a, const Rig& b) {
    for (size_t i = 0; i < 2; ++i) {
        // The records are the same up to the group pointer, which names each rig's own group.
        const size_t from = sizeof(a.layers[0]._group);
        if (std::memcmp(a.layerMem + i * sizeof(Layer) + from, b.layerMem + i * sizeof(Layer) + from,
                        sizeof(Layer) - from) != 0)
            return false;
        if (a.layers[i]._group != a.group || b.layers[i]._group != b.group) return false;
    }
    return a.state._instanced == b.state._instanced && a.state._layers._size == b.state._layers._size &&
           std::memcmp(&a.rootOffset, &b.rootOffset, sizeof(a.rootOffset)) == 0 &&
           std::memcmp(static_cast<const void*>(a.interp), static_cast<const void*>(b.interp),
                       sizeof(a.interp)) == 0;
}

// Both paths from the same clock: true when the state is steady and they agree.
bool PathsAgree(int64_t time, int64_t duration, int64_t deltaTicks, bool rootOnly) {
    Rig full;
    Rig fast;
    full.SetClock(time, duration);
    fast.SetClock(time, duration);
    if (fast.Classify() != Term::Steady) return false;
    const int calls = StandInCalls();
    const bool updated = full.Full(deltaTicks, rootOnly);
    Graphics::SteadyTick::Advance(fast.state, deltaTicks);
    return updated && StandInCalls() == calls && SameResult(full, fast) && fast.Classify() == Term::Steady;
}

// A small deterministic generator (splitmix64): the sequence is the same everywhere.
struct Draw {
    uint64_t s = 0x9e3779b97f4a7c15ull;
    uint64_t Next() {
        s += 0x9e3779b97f4a7c15ull;
        uint64_t z = s;
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
        return z ^ (z >> 31);
    }
    int64_t Below(int64_t n) { return static_cast<int64_t>(Next() % static_cast<uint64_t>(n)); }
};

// The text between the two markers, without `//` comments and whitespace.
bool PinnedText(const char* path, std::string& out) {
    FILE* f = std::fopen(path, "rb");
    if (f == nullptr) return false;
    std::string text;
    char buf[4096];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) text.append(buf, n);
    std::fclose(f);
    // Whole comment lines, so that the prose and the literals naming the markers do not match.
    const size_t begin = text.find("\n// [STEADY-PINNED begin]");
    const size_t end = text.find("\n// [STEADY-PINNED end]");
    if (begin == std::string::npos || end == std::string::npos || end < begin) return true;   // out is empty
    for (size_t i = text.find('\n', begin + 1); i < end; ++i) {
        if (text[i] == '/' && text[i + 1] == '/') {
            i = text.find('\n', i);
            continue;
        }
        const char c = text[i];
        if (c != ' ' && c != '\t' && c != '\r' && c != '\n') out.push_back(c);
    }
    return true;
}

}  // namespace

UNIT_TEST(SteadyTick_UpdateCopyIsCurrent) {
    std::string production;
    std::string copy;
    if (!PinnedText("src/engine/graphics/wave27_lane_gfxbig.cpp", production) ||
        !PinnedText("tests/unit/steady_tick_test.cpp", copy))
        UNIT_SKIP("the pinned sources are not readable: run the unit from the repository root");
    CHECK(production.size() > 1000);
    CHECK(production == copy);
}

UNIT_TEST(SteadyTick_WrapEdgesMatchUpdate) {
    const int64_t durations[] = {1, 2, 7, 1000, 1266666};
    for (const int64_t duration : durations) {
        const int64_t times[] = {0, 1, duration / 2, duration - 1, duration, duration + 1, 3 * duration, -5};
        for (const int64_t time : times) {
            const int64_t left = duration - time;
            const int64_t deltas[] = {1,        left - 1,     left,         left + 1,  duration - 1,
                                      duration, duration + 1, 2 * duration, 10 * left, -3};
            for (const int64_t delta : deltas) {
                if (delta == 0) continue;
                CHECK(PathsAgree(time, duration, delta, false));
                CHECK(PathsAgree(time, duration, delta, true));
            }
        }
    }
    // By value: landing on the duration wraps to zero, one short of it does not.
    CHECK_EQ(Graphics::SteadyTick::NextTime(900, 100, 1000), static_cast<int64_t>(0));
    CHECK_EQ(Graphics::SteadyTick::NextTime(900, 99, 1000), static_cast<int64_t>(999));
    CHECK_EQ(Graphics::SteadyTick::NextTime(900, 3100, 1000), static_cast<int64_t>(0));
    CHECK_EQ(Graphics::SteadyTick::NextTime(900, 3099, 1000), static_cast<int64_t>(999));
}

UNIT_TEST(SteadyTick_RandomClocksMatchUpdate) {
    Draw draw;
    int bad = 0;
    for (int i = 0; i < 20000; ++i) {
        const int64_t duration = 1 + draw.Below((i & 1) != 0 ? 40 : 10000000);
        const int64_t time = draw.Below(duration + duration / 4 + 1);
        const int64_t delta = 1 + draw.Below(3 * duration);
        if (!PathsAgree(time, duration, delta, (i & 2) != 0)) ++bad;
    }
    CHECK_EQ(bad, 0);

    // A long run of one model: the two clocks never part.
    Rig full;
    Rig fast;
    full.SetClock(0, 1266666);
    fast.SetClock(0, 1266666);
    for (int i = 0; i < 20000; ++i) {
        const int64_t delta = 1 + draw.Below(50000);
        full.Full(delta, (i % 10) != 9);
        Graphics::SteadyTick::Advance(fast.state, delta);
        if (!SameResult(full, fast)) ++bad;
    }
    CHECK_EQ(bad, 0);
}

// Every term in turn: the state is refused, and the full tick does something to it that advancing
// the clock would not have done. (Duration has no such half: retail's wrap never ends there.)
UNIT_TEST(SteadyTick_EachTermTakesTheFullPath) {
    struct Case {
        Term term;
        void (*spoil)(Rig& rig);
        bool runs;
    };
    const Case cases[] = {
        {Term::Layers, [](Rig& r) { r.state._layers._size = 0; }, false},
        {Term::Layers, [](Rig& r) { r.state._layers._size = 2; }, true},
        {Term::NotPooled, [](Rig& r) { r.layers[0]._handle = -1; }, true},
        {Term::NotInstanced, [](Rig& r) { r.state._instanced = false; }, true},
        {Term::RootOffset, [](Rig& r) { r.rootOffset.x = 0.25f; }, true},
        {Term::RootOffset, [](Rig& r) { r.rootOffset.y = 0.25f; }, true},
        {Term::RootOffset, [](Rig& r) { r.rootOffset.z = -0.0f; }, true},
        {Term::Speed, [](Rig& r) { r.layers[0]._speed = 2.0f; }, true},
        {Term::Speed, [](Rig& r) { r.layers[0]._speed = 0.0f; }, true},
        {Term::Speed, [](Rig& r) { r.layers[0]._speed = std::numeric_limits<float>::quiet_NaN(); }, false},
        {Term::Fade,
         [](Rig& r) {
             r.layers[0]._fadeLength._ticks = 5000;
             r.layers[0]._fadeRemaining._ticks = 5000;
         },
         true},
        {Term::NotRestarted, [](Rig& r) { r.layers[0]._restarted = false; }, true},
        {Term::NotLooping, [](Rig& r) { r.clips[0]._looping = false; }, true},
        {Term::LoopFrame, [](Rig& r) { r.clips[0]._loopFrame = 15; }, true},
        {Term::Events, [](Rig& r) { r.clips[0]._events._size = 1; }, true},
        {Term::Duration, [](Rig& r) { r.clips[0]._duration = 0; }, false},
        {Term::Duration, [](Rig& r) { r.clips[0]._duration = -1; }, false},
    };
    for (const Case& c : cases) {
        Rig full;
        Rig fast;
        full.SetClock(900, 1000);
        fast.SetClock(900, 1000);
        CHECK(full.Classify() == Term::Steady);
        c.spoil(full);
        c.spoil(fast);
        CHECK(full.Classify() == c.term);
        if (!c.runs) continue;
        const int calls = StandInCalls();
        full.Full(300, true);   // over the end of the clip
        Graphics::SteadyTick::Advance(fast.state, 300);
        CHECK(StandInCalls() != calls || !SameResult(full, fast));
    }
}

// The two terms read off the MeshInstance and the delta.
UNIT_TEST(SteadyTick_MeshTerms) {
    Rig rig;
    rig.SetClock(900, 1000);
    alignas(8) unsigned char mem[sizeof(Graphics::MeshInstance)];
    std::memset(mem, 0, sizeof(mem));
    Graphics::MeshInstance* const mesh = reinterpret_cast<Graphics::MeshInstance*>(mem);   // LEFT: zeroed record
    mesh->_animation._instanced = true;
    mesh->_animation._layers._data = rig.layers;
    mesh->_animation._layers._size = 1;
    CHECK(Graphics::SteadyTick::Classify(*mesh, 300) == Term::Steady);
    CHECK(Graphics::SteadyTick::Classify(*mesh, 0) == Term::ZeroTime);
    mesh->_attached._size = 1;
    CHECK(Graphics::SteadyTick::Classify(*mesh, 300) == Term::Attached);

    // A zero delta is a snapshot of the poses, not a tick.
    Rig full;
    full.Full(0, false);
    for (const NodeState& node : full.interp) {
        CHECK_EQ(node._previous.translation.x, node._current.translation.x);
    }
}
