// ============================================================================
// src/ext/render_pipe/snapshot.cpp -- RENDERPIPE: the frozen copies of a packet's
// geometry (snapshot.h)
// ============================================================================
// NOT RETAIL. ext.render_pipe (docs/android/P13_OVERLAP.md section 2.2).
//
// What each copy carries, from the bodies pass 2 runs on it:
//   MeshInstance        Draw, GetBones, GetInstanceTransform, GetNodeToWorld,
//                       SetSharedInstanceData, SkinMemo: the Geometry header,
//                       _mesh (a resource), _materials, _animation (+ the
//                       instanced record, frozen: _nodes, _pose, its layers),
//                       _nodes, _rootAnimationOffset, _color
//   EdgeMeshInstance    Draw, GetInstanceTransform: the header, _mesh, and
//                       _followed, re-pointed at the followed mesh's copy; the
//                       EdgeMesh itself is pinned (resource_pin.h)
//   ParticleInstance /  Draw, GetInstanceTransform, ext.draw_batch's smoke run:
//   ParticleSystemInstance / TornadoInstance
//                       the header and the _boundsPtr record with its _records
//   StatusIconGeometry  Draw: inline fields and a sprite sheet (a resource)
//   WeatherParticleGeometry  Draw: _descriptor (a resource), _particles, _indices
//   WorldGeometry       Draw's decal / road modes and ext.draw_batch's decal run:
//                       the header, _transform / _opacity, the two batch arrays
//                       (the batches the packet draws deep, the others emptied).
//                       Its other modes keep the live object (P13_OVERLAP 2.2).
// Pointers into the live object's graph that pass 2 never follows stay as they
// are (Geometry::_attached / _attachParent, WorldGeometry's terrain arrays).
// ============================================================================
#include "ext/render_pipe/snapshot.h"
#include "ext/render_pipe/snapshot_table.h"
#include "ext/render_pipe/resource_pin.h"   // SlotPins: the EdgeMeshes a packet shares (P13_OVERLAP 2.8)
#include "ext/better_trees/falling_leaves.h"   // LeavesLiveGeometry: the one geometry kept live whole

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <functional>   // std::hash<const void*>, std::less<const void*>: no pointer casts
#include <memory>
#include <type_traits>
#include <typeinfo>
#include <vector>

#include "graphics/AnimationManager.h"
#include "graphics/AnimationState.h"
#include "graphics/Camera.h"        // Renderer, RendererDrawItem, RendererDrawGroup, RendererDrawable
#include "graphics/Geometry.h"
#include "graphics/Mesh.h"
#include "graphics/ParticleInstance.h"
#include "graphics/SunLight.h"
#include "Component/StatusIconComponent.h"
#include "Game/Tornado.h"
#include "Game/WeatherParticleGeometry.h"
#include "Game/WorldGeometry.h"
#include "Game/WorldGeometryElements.h"
#include "system/parallel_for.h"   // System::ParallelFor: pass B's copies (CopyAll)

namespace Ext {
namespace RenderPipe {
namespace {

using Graphics::Geometry;
using Graphics::InstancedAnimationState;
using Graphics::MeshInstance;

static_assert(__STDCPP_DEFAULT_NEW_ALIGNMENT__ >= 16, "the arena's base is 16-byte aligned");
constexpr size_t kAlign = 16;

constexpr size_t Round(size_t n) {
    return (n + kAlign - 1) & ~(kAlign - 1);
}

template <class T>
size_t ArrayBytes(int32_t count) {
    return count > 0 ? Round(static_cast<size_t>(count) * sizeof(T)) : 0;
}

// Arena bytes viewed as the copy they hold.
template <class T>
T* Place(unsigned char* at) {
    return static_cast<T*>(static_cast<void*>(at));   // CAST-OK: alloc_header
}

// One Renderer slot's copies. `begin` / `end` bound the last snapshot's bytes; the main
// thread alone writes them (BuildSnapshot, FreeSnapshots) and both threads read them
// without a lock in FrozenInstancedState, hence the atomics (relaxed: see there).
struct Arena {
    std::unique_ptr<unsigned char[]>        storage;
    size_t                                  capacity = 0;
    std::atomic<const unsigned char*>       begin{nullptr};
    std::atomic<const unsigned char*>       end{nullptr};

    unsigned char* Base() const { return storage.get(); }
    bool Holds(const void* p) const {
        const std::less<const void*> before;
        const unsigned char* const b = begin.load(std::memory_order_relaxed);
        const unsigned char* const e = end.load(std::memory_order_relaxed);
        return b != nullptr && !before(p, b) && before(p, e);
    }
    void Clear() {
        begin.store(nullptr, std::memory_order_relaxed);
        end.store(nullptr, std::memory_order_relaxed);
    }
};

Arena g_arenas[2];

// The word before a MeshInstance copy: its frozen instanced record (null: not instanced).
struct alignas(16) MeshHeader {
    const InstancedAnimationState* frozen;
    const MeshInstance*            copy;
};

enum class Kind : uint8_t { Mesh, Edge, Particle, StatusIcon, Weather, WorldBatches };

struct Entry {
    const Geometry* live   = nullptr;
    Geometry*       copy   = nullptr;
    size_t          offset = 0;     // in the arena
    size_t          size   = 0;     // sizeof the object's dynamic type
    Kind            kind   = Kind::Mesh;
    int32_t         state  = -1;    // Mesh, instanced: the index of its frozen record
};

struct StateEntry {
    const InstancedAnimationState* live   = nullptr;
    InstancedAnimationState*       copy   = nullptr;
    size_t                         offset = 0;
};

// The builder's scratch, kept across frames (main thread only).
struct Builder {
    std::vector<Entry>      entries;
    std::vector<StateEntry> states;
    PointerTable            geometries;
    PointerTable            stateTable;
    std::vector<uint32_t>   decalMark;   // per WorldGeometry::_decals index: drawn this packet
    std::vector<uint32_t>   roadMark;
    // Per marked batch: the arena offset of its vertices and indices. They are reserved when the
    // batch is marked, after any entry admitted since the WorldGeometry, so not next to its arrays.
    std::vector<size_t>     decalAt;
    std::vector<size_t>     roadAt;
    uint32_t                markGen = 0;
    const WorldGeometry*    world   = nullptr;
    std::vector<int32_t>    itemEntry;   // the lean builder: per draw item in walk order, its entry
    size_t                  lastDistinct = 0;   // the lean builder: its last snapshot's entries
    // A geometry whose items keep the live object whatever their key: ext.better_trees' falling
    // leaves (falling_leaves.h LeavesLiveGeometry: its Draw reads nothing a step writes). Null: none.
    const Geometry*         keepLive = nullptr;
};
Builder g_builder;

const InstancedAnimationState* LiveInstancedState(const MeshInstance& mi) {
    const int32_t handle = mi._animation._layers._data[mi._animation._layers._size - 1]._handle;
    return &Graphics::AnimationManager::_singleton
                ->_instances._data[Graphics::AnimationManager::HandleInstance(handle)]
                ._states._data[Graphics::AnimationManager::HandleState(handle)];
}

size_t StateBytes(const InstancedAnimationState& s) {
    return Round(sizeof(InstancedAnimationState)) +
           ArrayBytes<Graphics::AnimationState::Layer>(s._state._layers._size) +
           ArrayBytes<Math::Transform>(s._pose._size) +
           ArrayBytes<Graphics::InterpolatedState<Math::Transform>>(s._nodes._size);
}

size_t MeshBytes(const MeshInstance& mi) {
    return Round(sizeof(MeshHeader)) + Round(sizeof(MeshInstance)) +
           ArrayBytes<Object::ExternalPtr<Graphics::MaterialInstance>>(mi._materials._size) +
           ArrayBytes<Graphics::AnimationState::Layer>(mi._animation._layers._size) +
           ArrayBytes<Graphics::InterpolatedState<Math::Transform>>(mi._nodes._size);
}

// The copy's array header still points at the live elements: copy them to `at` and point at them.
template <class A>
void DeepCopy(A& array, unsigned char*& at) {
    using T = std::remove_reference_t<decltype(*array._data)>;
    if (array._data == nullptr) return;
    const int32_t n = array._size > 0 ? array._size : 0;
    if (n > 0) std::memcpy(at, array._data, static_cast<size_t>(n) * sizeof(T));
    array._data     = Place<T>(at);
    array._capacity = n;
    at += ArrayBytes<T>(n);
}

template <class T>
void DeepCopyRaw(RawArray<T>& array, unsigned char*& at) {
    if (array.data == nullptr) return;
    const int32_t n = array.size > 0 ? array.size : 0;
    if (n > 0) std::memcpy(at, array.data, static_cast<size_t>(n) * sizeof(T));
    array.data     = Place<T>(at);
    array.capacity = n;
    at += ArrayBytes<T>(n);
}

// Pass A: the entry for `g`, made (and its bytes counted) the first time it is seen.
// Returns its index, or -1 with `why` set when the type is not covered.
int32_t Admit(Builder& b, const Geometry* g, size_t& bytes, const char** why);

// What AdmitMesh reads of a MeshInstance and its instanced state, read ahead (the lean
// builder's pre-pass, ReadAhead): `meshBytes` 0 = the geometry is not a MeshInstance.
struct MeshFacts {
    uint32_t                       meshBytes  = 0;
    uint32_t                       stateBytes = 0;   // `state` non-null: StateBytes(*state)
    const InstancedAnimationState* state      = nullptr;   // instanced: LiveInstancedState
};

MeshFacts ReadMeshFacts(const MeshInstance& mi) {
    MeshFacts f;
    f.meshBytes = static_cast<uint32_t>(MeshBytes(mi));
    if (mi._animation._instanced && mi._animation._layers._size > 0) {
        f.state      = LiveInstancedState(mi);
        f.stateBytes = static_cast<uint32_t>(StateBytes(*f.state));
    }
    return f;
}

// AdmitMesh on facts already read (`facts` as ReadMeshFacts gives them for `mi`).
int32_t AdmitMeshFacts(Builder& b, const MeshInstance* mi, const MeshFacts& facts, size_t& bytes) {
    const int32_t index = static_cast<int32_t>(b.entries.size());
    const int32_t found = b.geometries.Find(mi, index);
    if (found >= 0) return found;
    Entry e;
    e.live = mi;
    e.kind = Kind::Mesh;
    e.size = sizeof(MeshInstance);
    e.offset = bytes;
    bytes += facts.meshBytes;
    if (facts.state != nullptr) {
        const InstancedAnimationState* const live = facts.state;
        const int32_t stateIndex = static_cast<int32_t>(b.states.size());
        int32_t s = b.stateTable.Find(live, stateIndex);
        if (s < 0) {
            StateEntry se;
            se.live   = live;
            se.offset = bytes;
            bytes += facts.stateBytes;
            b.states.push_back(se);
            s = stateIndex;
        }
        e.state = s;
    }
    b.entries.push_back(e);
    return index;
}

int32_t AdmitMesh(Builder& b, const MeshInstance* mi, size_t& bytes) {
    return AdmitMeshFacts(b, mi, ReadMeshFacts(*mi), bytes);
}

int32_t Admit(Builder& b, const Geometry* g, size_t& bytes, const char** why) {
    const int32_t known = b.geometries.Find(g, -1);
    if (known >= 0) return known;
    const std::type_info& t = typeid(*g);
    if (t == typeid(MeshInstance)) return AdmitMesh(b, static_cast<const MeshInstance*>(g), bytes);

    Entry e;
    e.live = g;
    e.offset = bytes;
    if (t == typeid(Graphics::EdgeMeshInstance)) {
        const auto* const edge = static_cast<const Graphics::EdgeMeshInstance*>(g);
        if (edge->_followed != nullptr) {
            if (typeid(*edge->_followed) != typeid(MeshInstance)) {
                *why = typeid(*edge->_followed).name();
                return -1;
            }
            AdmitMesh(b, edge->_followed, bytes);
            e.offset = bytes;
        }
        e.kind = Kind::Edge;
        e.size = sizeof(Graphics::EdgeMeshInstance);
        bytes += Round(e.size);
    } else if (t == typeid(Graphics::ParticleInstance) || t == typeid(Graphics::ParticleSystemInstance) ||
               t == typeid(TornadoInstance)) {
        const auto* const pi = static_cast<const Graphics::ParticleInstance*>(g);
        e.kind = Kind::Particle;
        e.size = t == typeid(Graphics::ParticleInstance)         ? sizeof(Graphics::ParticleInstance)
                 : t == typeid(Graphics::ParticleSystemInstance) ? sizeof(Graphics::ParticleSystemInstance)
                                                                 : sizeof(TornadoInstance);
        bytes += Round(e.size);
        if (pi->_boundsPtr != nullptr) {
            bytes += Round(sizeof(RtGraphics::ParticleBoundsRecord)) +
                     ArrayBytes<RtGraphics::ParticleRecord>(pi->_boundsPtr->_records._size);
        }
    } else if (t == typeid(StatusIconGeometry)) {
        e.kind = Kind::StatusIcon;
        e.size = sizeof(StatusIconGeometry);
        bytes += Round(e.size);
    } else if (t == typeid(WeatherParticleGeometry)) {
        const auto* const w = static_cast<const WeatherParticleGeometry*>(g);
        e.kind = Kind::Weather;
        e.size = sizeof(WeatherParticleGeometry);
        bytes += Round(e.size) + ArrayBytes<WeatherParticle>(w->_particles.size) +
                 ArrayBytes<uint16_t>(w->_indices._size);
    } else if (t == typeid(WorldGeometry)) {
        // Only its decal / road items reach here (the caller keeps the others live).
        const auto* const world = static_cast<const WorldGeometry*>(g);
        if (b.world != nullptr) {
            *why = "a second WorldGeometry";
            return -1;
        }
        b.world = world;
        e.kind = Kind::WorldBatches;
        e.size = sizeof(WorldGeometry);
        bytes += Round(e.size) + ArrayBytes<GeometryBatch>(world->_decals._size) +
                 ArrayBytes<GeometryBatch>(world->_roadBatches._size);
        // The drawn batches' vertices and indices are counted as the items mark them.
    } else {
        *why = t.name();
        return -1;
    }
    const int32_t index = static_cast<int32_t>(b.entries.size());
    b.geometries.Find(g, index);
    b.entries.push_back(e);
    return index;
}

// A decal / road item: mark its batch (counted once).
bool MarkBatch(Builder& b, uint32_t mode, uint32_t key, size_t& bytes) {
    const WorldGeometry& world = *b.world;
    const bool decal = mode == WorldGeometry::DrawKey::kModeDecal;
    const GeometryBatchArray& array = decal ? world._decals : world._roadBatches;
    std::vector<uint32_t>& marks = decal ? b.decalMark : b.roadMark;
    std::vector<size_t>& at = decal ? b.decalAt : b.roadAt;
    const int32_t index = static_cast<int32_t>(key & WorldGeometry::DrawKey::kIndexMask);
    if (array._data == nullptr || index < 0 || index >= array._size) return false;
    if (marks.size() < static_cast<size_t>(array._size)) {
        marks.resize(static_cast<size_t>(array._size), 0);
        at.resize(static_cast<size_t>(array._size), 0);
    }
    if (marks[static_cast<size_t>(index)] == b.markGen) return true;
    marks[static_cast<size_t>(index)] = b.markGen;
    at[static_cast<size_t>(index)] = bytes;
    const GeometryBatch& batch = array._data[index];
    bytes += ArrayBytes<GeometryBatchVertex>(batch.vertices._size) + ArrayBytes<uint16_t>(batch.indices._size);
    return true;
}

// Pass B, one entry: the copy at its offset.
void CopyState(StateEntry& s, unsigned char* base) {
    unsigned char* at = base + s.offset;
    std::memcpy(at, s.live, sizeof(InstancedAnimationState));
    InstancedAnimationState* const copy = Place<InstancedAnimationState>(at);
    at += Round(sizeof(InstancedAnimationState));
    DeepCopy(copy->_state._layers, at);
    DeepCopy(copy->_pose, at);
    DeepCopy(copy->_nodes, at);
    s.copy = copy;
}

void CopyMesh(Entry& e, const Builder& b, unsigned char* base) {
    unsigned char* at = base + e.offset;
    MeshHeader* const header = Place<MeshHeader>(at);
    at += Round(sizeof(MeshHeader));
    std::memcpy(at, e.live, sizeof(MeshInstance));
    MeshInstance* const copy = Place<MeshInstance>(at);
    at += Round(sizeof(MeshInstance));
    DeepCopy(copy->_materials, at);
    DeepCopy(copy->_animation._layers, at);
    DeepCopy(copy->_nodes, at);
    header->frozen = e.state >= 0 ? b.states[static_cast<size_t>(e.state)].copy : nullptr;
    header->copy   = copy;
    e.copy = copy;
}

void CopyParticle(Entry& e, unsigned char* base) {
    unsigned char* at = base + e.offset;
    std::memcpy(at, e.live, e.size);
    auto* const copy = Place<Graphics::ParticleInstance>(at);
    at += Round(e.size);
    if (copy->_boundsPtr != nullptr) {
        std::memcpy(at, copy->_boundsPtr, sizeof(RtGraphics::ParticleBoundsRecord));
        auto* const record = Place<RtGraphics::ParticleBoundsRecord>(at);
        at += Round(sizeof(RtGraphics::ParticleBoundsRecord));
        DeepCopy(record->_records, at);
        copy->_boundsPtr = record;
    }
    e.copy = copy;
}

void CopyWorld(Entry& e, const Builder& b, unsigned char* base) {
    unsigned char* at = base + e.offset;
    std::memcpy(at, e.live, sizeof(WorldGeometry));
    auto* const copy = Place<WorldGeometry>(at);
    at += Round(sizeof(WorldGeometry));
    for (int pass = 0; pass < 2; ++pass) {
        GeometryBatchArray& array = pass == 0 ? copy->_decals : copy->_roadBatches;
        const std::vector<uint32_t>& marks = pass == 0 ? b.decalMark : b.roadMark;
        const std::vector<size_t>& reserved = pass == 0 ? b.decalAt : b.roadAt;
        if (array._data == nullptr) continue;
        const int32_t n = array._size > 0 ? array._size : 0;
        if (n > 0) std::memcpy(at, array._data, static_cast<size_t>(n) * sizeof(GeometryBatch));
        GeometryBatch* const batches = Place<GeometryBatch>(at);
        array._data     = batches;
        array._capacity = n;
        at += ArrayBytes<GeometryBatch>(n);
        for (int32_t i = 0; i < n; ++i) {
            GeometryBatch& batch = batches[i];
            const bool drawn = static_cast<size_t>(i) < marks.size() && marks[static_cast<size_t>(i)] == b.markGen;
            if (drawn) {
                // At the bytes MarkBatch reserved: the ones after this entry's arrays may
                // belong to an entry admitted after it.
                unsigned char* data = base + reserved[static_cast<size_t>(i)];
                DeepCopy(batch.vertices, data);
                DeepCopy(batch.indices, data);
            } else {
                // Never read for this packet: emptied rather than left pointing at live data.
                batch.vertices._data     = nullptr;
                batch.vertices._size     = 0;
                batch.vertices._capacity = 0;
                batch.indices._data      = nullptr;
                batch.indices._size      = 0;
                batch.indices._capacity  = 0;
            }
        }
    }
    e.copy = copy;
}

void CopyEntry(Entry& e, const Builder& b, unsigned char* base) {
    switch (e.kind) {
    case Kind::Mesh:
        CopyMesh(e, b, base);
        break;
    case Kind::Particle:
        CopyParticle(e, base);
        break;
    case Kind::Weather: {
        unsigned char* at = base + e.offset;
        std::memcpy(at, e.live, sizeof(WeatherParticleGeometry));
        auto* const copy = Place<WeatherParticleGeometry>(at);
        at += Round(sizeof(WeatherParticleGeometry));
        DeepCopyRaw(copy->_particles, at);
        DeepCopy(copy->_indices, at);
        e.copy = copy;
        break;
    }
    case Kind::WorldBatches:
        CopyWorld(e, b, base);
        break;
    case Kind::Edge:
    case Kind::StatusIcon: {
        unsigned char* const at = base + e.offset;
        std::memcpy(at, e.live, e.size);
        e.copy = Place<Geometry>(at);
        break;
    }
    }
}

// The per-packet reset and the drawables rule, shared by both builders. Returns false with
// `result.refused` set when a drawable is not the sun. The geometry table is sized for
// `lastDistinct` geometries (ExpectedGeometries; 0: one per draw item, the reference's size).
bool BeginBuild(Builder& b, const Graphics::Renderer& r, SnapshotResult& result, size_t& itemCount,
                size_t lastDistinct) {
    const size_t lastStates = b.states.size();
    b.entries.clear();
    b.states.clear();
    b.world = nullptr;
    b.keepLive = Ext::BetterTrees::LeavesLiveGeometry();
    ++b.markGen;
    if (b.markGen == 0) {
        std::fill(b.decalMark.begin(), b.decalMark.end(), 0u);
        std::fill(b.roadMark.begin(), b.roadMark.end(), 0u);
        b.markGen = 1;
    }
    itemCount = 0;
    for (int32_t gi = 0; gi < r._drawGroupsUsed && gi < r._drawGroups._size; ++gi) {
        for (const auto& list : r._drawGroups._data[gi]._items) itemCount += static_cast<size_t>(list._size);
    }
    b.geometries.Reset(ExpectedGeometries(itemCount, lastDistinct));
    b.stateTable.Reset(std::max<size_t>(64, lastStates));

    for (int32_t i = 0; i < r._drawables._size; ++i) {
        const Graphics::Light* const light = r._drawables._data[i]._object;
        if (light == nullptr || typeid(*light) != typeid(Graphics::SunLight)) {
            result.refused = light != nullptr ? typeid(*light).name() : "a null drawable";
            return false;
        }
    }
    return true;
}

// How far ahead pass A / pass B hint the lines they will read (items, entries).
constexpr int32_t kItemAhead  = 8;
constexpr size_t  kEntryAhead = 4;

// Pass B's copies of entries [begin, end).
void CopyRange(Builder& b, unsigned char* base, size_t begin, size_t end) {
    const size_t n = end;
    for (size_t i = begin; i < n; ++i) {
        // Hints only (issue #253): pass A read the object's sizes, not the arrays the copy
        // reads; the entry ahead's arrays start on these lines.
        if (i + kEntryAhead < n && b.entries[i + kEntryAhead].kind == Kind::Mesh) {
            const auto* const ahead = static_cast<const MeshInstance*>(b.entries[i + kEntryAhead].live);
            __builtin_prefetch(ahead->_materials._data);
            __builtin_prefetch(ahead->_animation._layers._data);
            __builtin_prefetch(ahead->_nodes._data);
        }
        CopyEntry(b.entries[i], b, base);
    }
}

// Below this many entries pass B stays on the calling thread (a fork-join wakes every
// worker: ~10-50 us, parallel_for.h).
constexpr size_t kParallelMinEntries = 4096;

// Pass B, shared by both builders: the arena, then the copies, then the edge meshes at
// their followed mesh's copy. Returns the arena's base.
//
// `parallel` (the lean builder): the entries' copies run on the System::Parallel pool with
// the calling thread. The split is exact (parallel_for.h's rule): each entry's copy reads
// only its live object and arrays, the builder's records and its state's copy (made above,
// before the fork), and writes only its own arena bytes [offset, offset + its bytes) and its
// own Entry::copy; nothing else runs while the main thread waits in the join (the sim is
// quiescent, the render thread reads only the other slot's arena). The reference builder
// copies on one thread, so COMPPROF=4 compares the two (RenderPipeSnapshotLean).
unsigned char* CopyAll(Builder& b, int32_t slot, size_t bytes, bool parallel) {
    Arena& arena = g_arenas[slot & 1];
    arena.Clear();   // nothing of the slot is a copy until its items point at the new ones
    if (arena.capacity < bytes) {
        const size_t grown = bytes + bytes / 2 + 4096;
        arena.storage.reset(new unsigned char[grown]);
        arena.capacity = grown;
    }
    unsigned char* const base = arena.Base();
    for (StateEntry& s : b.states) CopyState(s, base);
    const size_t n = b.entries.size();
    if (parallel && n >= kParallelMinEntries) {
        System::ParallelFor(0, static_cast<int>(n), 0, [&b, base](int begin, int end) {
            CopyRange(b, base, static_cast<size_t>(begin), static_cast<size_t>(end));
        });
    } else {
        CopyRange(b, base, 0, n);
    }
    // An edge mesh follows its mesh's copy. Its EdgeMesh stays shared (a step may delete a
    // HighlightComponent's outline): the slot's pins hold it (resource_pin.h).
    PinSet& pins = SlotPins(slot);
    pins.Clear();
    for (Entry& e : b.entries) {
        if (e.kind != Kind::Edge) continue;
        auto* const edge = static_cast<Graphics::EdgeMeshInstance*>(e.copy);
        pins.Add(edge->_mesh.Get());
        if (edge->_followed == nullptr) continue;
        const int32_t followed = b.geometries.Find(edge->_followed, -1);
        edge->_followed = static_cast<MeshInstance*>(b.entries[static_cast<size_t>(followed)].copy);
    }
    return base;
}

// Below this many draw items the lean builder reads its meshes in pass A itself.
constexpr size_t kReadAheadMinItems = 8192;

// The lean builder's pre-pass scratch: per draw item in walk order, its geometry and, for a
// MeshInstance, the facts AdmitMesh reads of it (meshBytes 0 for any other type).
struct ReadAheadScratch {
    std::vector<const Geometry*> geometry;
    std::vector<MeshFacts>       facts;
};
ReadAheadScratch g_readAhead;

// The lean builder's pre-pass, on the System::Parallel pool with the calling thread: every
// item's MeshFacts, so pass A admits a mesh without reading its object (the first sight of
// each of ~23k geometries a packet was a cache miss on the main thread). The split is exact
// (parallel_for.h's rule): an item's facts read only its geometry and that geometry's
// AnimationManager record, which nothing writes while the main thread waits in the join, and
// write only the item's own slot; pass A then makes the same admissions from the same values.
// False (no pre-pass) for a packet under kReadAheadMinItems.
bool ReadAhead(const Graphics::Renderer& r, size_t itemCount, ReadAheadScratch& s) {
    if (itemCount < kReadAheadMinItems) return false;
    if (s.geometry.size() < itemCount) {
        s.geometry.resize(itemCount);
        s.facts.resize(itemCount);
    }
    size_t at = 0;
    for (int32_t gi = 0; gi < r._drawGroupsUsed && gi < r._drawGroups._size; ++gi) {
        for (const auto& list : r._drawGroups._data[gi]._items) {
            for (int32_t k = 0; k < list._size; ++k) s.geometry[at++] = list._data[k]._geometry;
        }
    }
    System::ParallelFor(0, static_cast<int>(at), 0, [&s](int begin, int end) {
        for (int i = begin; i < end; ++i) {
            const Geometry* const g = s.geometry[static_cast<size_t>(i)];
            MeshFacts facts;
            if (g != nullptr && typeid(*g) == typeid(MeshInstance)) {
                facts = ReadMeshFacts(*static_cast<const MeshInstance*>(g));
            }
            s.facts[static_cast<size_t>(i)] = facts;
        }
    });
    return true;
}

void Publish(int32_t slot, unsigned char* base, size_t bytes) {
    Arena& arena = g_arenas[slot & 1];
    arena.begin.store(base, std::memory_order_relaxed);
    arena.end.store(base + bytes, std::memory_order_relaxed);
}

// The reference builder: the snapshot as it was built up to issue #253. Pass A tests every
// item's type and probes the table for it, pass C probes again. COMPPROF=4 runs it after the
// lean one on the same items and compares (VerifiedBuild).
SnapshotResult BuildReference(Builder& b, int32_t slot, Graphics::Renderer& r) {
    SnapshotResult result;
    size_t itemCount = 0;
    if (!BeginBuild(b, r, result, itemCount, 0)) return result;

    // ---- pass A: admit every drawn geometry, count the bytes ------------------
    size_t bytes = 0;
    for (int32_t gi = 0; gi < r._drawGroupsUsed && gi < r._drawGroups._size; ++gi) {
        for (const auto& list : r._drawGroups._data[gi]._items) {
            for (int32_t k = 0; k < list._size; ++k) {
                const Graphics::RendererDrawItem& item = list._data[k];
                const Geometry* const g = item._geometry;
                if (g == nullptr) {
                    result.refused = "a null geometry";
                    return result;
                }
                if (g == b.keepLive) continue;   // the live object (Builder::keepLive)
                if (typeid(*g) == typeid(WorldGeometry)) {
                    const uint32_t key = item._node;
                    if (!WorldItemCopied(key)) continue;   // the live object (2.2)
                    const uint32_t mode = key & WorldGeometry::DrawKey::kModeMask;
                    const char* why = nullptr;
                    if (Admit(b, g, bytes, &why) < 0) {
                        result.refused = why;
                        return result;
                    }
                    if (!MarkBatch(b, mode, key, bytes)) {
                        result.refused = "a decal / road key out of range";
                        return result;
                    }
                    continue;
                }
                const char* why = nullptr;
                if (Admit(b, g, bytes, &why) < 0) {
                    result.refused = why;
                    return result;
                }
            }
        }
    }

    // ---- pass B: the arena, then the copies ---------------------------------
    unsigned char* const base = CopyAll(b, slot, bytes, false);

    // ---- pass C: every item at its copy -------------------------------------
    for (int32_t gi = 0; gi < r._drawGroupsUsed && gi < r._drawGroups._size; ++gi) {
        for (auto& list : r._drawGroups._data[gi]._items) {
            for (int32_t k = 0; k < list._size; ++k) {
                Graphics::RendererDrawItem& item = list._data[k];
                const int32_t index = b.geometries.Find(item._geometry, -1);
                if (index < 0) continue;
                // A WorldGeometry's other modes keep the live object, as pass A left them
                // (review F-219: they bound the copy's embedded buffers, and ext.better_water
                // took a strip slot per arena address).
                const Entry& e = b.entries[static_cast<size_t>(index)];
                if (e.kind == Kind::WorldBatches && !WorldItemCopied(item._node)) continue;
                item._geometry = e.copy;
            }
        }
    }

    Publish(slot, base, bytes);
    result.ok         = true;
    result.geometries = static_cast<uint32_t>(b.entries.size());
    result.bytes      = bytes;
    return result;
}

// The lean builder (issue #253). The same admissions in the same order, so the same entries,
// offsets and bytes; what it drops is repeated work per draw item:
//   * an item whose geometry is already an entry (other than the WorldGeometry) takes that
//     entry after one table probe -- none when it is the previous item's -- and its object
//     is not read (the reference's type test loaded every item's vptr and, off a match,
//     compared type names);
//   * pass A records each item's entry (Builder::itemEntry, in walk order), so pass C
//     re-points the items without probing the table again;
//   * the probe of the item kItemAhead on, and the arrays of the entry kEntryAhead on, are
//     hinted (prefetch);
//   * a large packet's mesh facts are read ahead on the System::Parallel pool (ReadAhead), and
//     its copies made there too (CopyAll); the reference builder does both on one thread, so
//     COMPPROF=4 compares the parallel arena with the sequential one;
//   * after that pre-pass, pass A reads the geometries from its dense array (8 bytes an item, the
//     draw item is 56) and touches a draw item only for a WorldGeometry's key;
//   * the geometry table is sized by the last snapshot's distinct geometries, not by the draw
//     items (ExpectedGeometries). An entry's index is its first-seen order, whatever the size.
// A WorldGeometry item, and an item whose geometry is not yet an entry, run the reference's
// steps unchanged.
SnapshotResult BuildLean(Builder& b, int32_t slot, Graphics::Renderer& r) {
    SnapshotResult result;
    size_t itemCount = 0;
    if (!BeginBuild(b, r, result, itemCount, b.lastDistinct)) return result;
    if (b.itemEntry.size() < itemCount) b.itemEntry.resize(itemCount);
    const bool ahead = ReadAhead(r, itemCount, g_readAhead);
    const Geometry* const* const dense = ahead ? g_readAhead.geometry.data() : nullptr;

    // ---- pass A: admit every drawn geometry, count the bytes, record each item's entry ----
    size_t   bytes  = 0;
    size_t   walked = 0;
    uint32_t reused = 0;
    uint32_t kept   = 0;
    LastEntry last;
    for (int32_t gi = 0; gi < r._drawGroupsUsed && gi < r._drawGroups._size; ++gi) {
        for (const auto& list : r._drawGroups._data[gi]._items) {
            for (int32_t k = 0; k < list._size; ++k) {
                const size_t at = walked++;
                const Geometry* g = nullptr;
                if (dense != nullptr) {
                    if (at + kItemAhead < itemCount) b.geometries.Prefetch(dense[at + kItemAhead]);
                    g = dense[at];
                } else {
                    if (k + kItemAhead < list._size) b.geometries.Prefetch(list._data[k + kItemAhead]._geometry);
                    g = list._data[k]._geometry;
                }
                if (g == nullptr) {
                    result.refused = "a null geometry";
                    return result;
                }
                if (last.Hit(g)) {
                    b.itemEntry[at] = last.index;
                    ++reused;
                    continue;
                }
                const int32_t known = b.geometries.Find(g, -1);
                if (known >= 0 && b.entries[static_cast<size_t>(known)].kind != Kind::WorldBatches) {
                    b.itemEntry[at] = known;
                    last.Set(g, known);
                    ++reused;
                    continue;
                }
                if (g == b.keepLive) {   // the live object (Builder::keepLive)
                    last.Clear();
                    b.itemEntry[at] = kKeepLive;
                    ++kept;
                    continue;
                }
                if (ahead && g_readAhead.facts[at].meshBytes != 0) {
                    // A MeshInstance's first sight: Admit's own route (its probe misses, its
                    // type is MeshInstance), on the facts the pre-pass read.
                    const auto* const mi = static_cast<const MeshInstance*>(g);
                    const int32_t index = AdmitMeshFacts(b, mi, g_readAhead.facts[at], bytes);
                    b.itemEntry[at] = index;
                    last.Set(g, index);
                    continue;
                }
                if (typeid(*g) == typeid(WorldGeometry)) {
                    last.Clear();
                    const uint32_t key = list._data[k]._node;
                    if (!WorldItemCopied(key)) {   // the live object (2.2)
                        b.itemEntry[at] = kKeepLive;
                        ++kept;
                        continue;
                    }
                    const uint32_t mode = key & WorldGeometry::DrawKey::kModeMask;
                    const char* why = nullptr;
                    const int32_t index = Admit(b, g, bytes, &why);
                    if (index < 0) {
                        result.refused = why;
                        return result;
                    }
                    if (!MarkBatch(b, mode, key, bytes)) {
                        result.refused = "a decal / road key out of range";
                        return result;
                    }
                    if (known >= 0) ++reused;
                    b.itemEntry[at] = index;
                    continue;
                }
                const char* why = nullptr;
                const int32_t index = Admit(b, g, bytes, &why);
                if (index < 0) {
                    result.refused = why;
                    return result;
                }
                b.itemEntry[at] = index;
                last.Set(g, index);
            }
        }
    }

    // ---- pass B: the arena, then the copies ---------------------------------
    unsigned char* const base = CopyAll(b, slot, bytes, true);

    // ---- pass C: every item at its copy, from the entry pass A recorded ------
    // The reference probed the table for the item's live geometry: the same entry, and
    // kKeepLive exactly where it skipped (a WorldGeometry item of another mode, review F-219,
    // or the Builder::keepLive geometry).
    size_t replayed = 0;
    for (int32_t gi = 0; gi < r._drawGroupsUsed && gi < r._drawGroups._size; ++gi) {
        for (auto& list : r._drawGroups._data[gi]._items) {
            for (int32_t k = 0; k < list._size; ++k) {
                const int32_t index = b.itemEntry[replayed++];
                if (index == kKeepLive) continue;
                list._data[k]._geometry = b.entries[static_cast<size_t>(index)].copy;
            }
        }
    }

    Publish(slot, base, bytes);
    result.ok         = true;
    result.geometries = static_cast<uint32_t>(b.entries.size());
    result.bytes      = bytes;
    b.lastDistinct    = b.entries.size();
    result.items      = static_cast<uint32_t>(walked);
    result.reused     = reused;
    result.kept       = kept;
    return result;
}

// COMPPROF=4's scratch (main thread only): the items' geometries before and after a build,
// the lean builder's arena bytes, and the reference builder's own scratch.
struct VerifyScratch {
    std::vector<const Geometry*> before;
    std::vector<const Geometry*> lean;
    std::vector<const Geometry*> reference;
    std::vector<unsigned char>   arena;
    Builder                      builder;
};
VerifyScratch g_verify;

void SaveItems(const Graphics::Renderer& r, std::vector<const Geometry*>& out) {
    out.clear();
    for (int32_t gi = 0; gi < r._drawGroupsUsed && gi < r._drawGroups._size; ++gi) {
        for (const auto& list : r._drawGroups._data[gi]._items) {
            for (int32_t k = 0; k < list._size; ++k) out.push_back(list._data[k]._geometry);
        }
    }
}

// The lean build, then the items back at their live geometries and the reference build on
// them into the same arena (same base: the lean build grew it to the bytes both count). The
// packet keeps the reference's copies; the result carries the bits of what differed.
SnapshotResult VerifiedBuild(int32_t slot, Graphics::Renderer& r) {
    VerifyScratch& v = g_verify;
    SaveItems(r, v.before);
    const SnapshotResult lean = BuildLean(g_builder, slot, r);
    SaveItems(r, v.lean);
    const unsigned char* const leanBase = g_arenas[slot & 1].Base();
    if (lean.ok) v.arena.assign(leanBase, leanBase + lean.bytes);

    size_t at = 0;
    for (int32_t gi = 0; gi < r._drawGroupsUsed && gi < r._drawGroups._size; ++gi) {
        for (auto& list : r._drawGroups._data[gi]._items) {
            for (int32_t k = 0; k < list._size; ++k) list._data[k]._geometry = v.before[at++];
        }
    }
    SnapshotResult ref = BuildReference(v.builder, slot, r);
    SaveItems(r, v.reference);

    uint32_t mismatch = 0;
    const bool sameRefusal = lean.refused == ref.refused ||
                             (lean.refused != nullptr && ref.refused != nullptr &&
                              std::strcmp(lean.refused, ref.refused) == 0);
    if (lean.ok != ref.ok || lean.geometries != ref.geometries || lean.bytes != ref.bytes || !sameRefusal) {
        mismatch |= 1u;
    }
    const unsigned char* const refBase = g_arenas[slot & 1].Base();
    if (lean.ok && ref.ok) {
        const bool sameBytes = refBase == leanBase && lean.bytes == ref.bytes &&
                               (ref.bytes == 0 || std::memcmp(v.arena.data(), refBase, ref.bytes) == 0);
        if (!sameBytes) mismatch |= 2u;
    }
    if (v.lean != v.reference) mismatch |= 4u;

    ref.items    = lean.items;
    ref.reused   = lean.reused;
    ref.kept     = lean.kept;
    ref.checked  = true;
    ref.mismatch = mismatch;
    return ref;
}

}  // namespace

SnapshotResult BuildSnapshot(int32_t slot, Graphics::Renderer& r, bool terrainEdit, bool verify) {
    if (terrainEdit) {
        SnapshotResult result;
        result.refused = "ext.terrain_edit";
        return result;
    }
    return verify ? VerifiedBuild(slot, r) : BuildLean(g_builder, slot, r);
}

// The seam is installed only while a packet with copies is in flight (render_pipe.cpp
// BeforePublish), so this runs on the main thread's pose lookups during those steps too:
// no thread_local (an emutls call per lookup under MinGW GCC: +10 % update at speed 50,
// P13_OVERLAP section 10), just the address. A live object never lies in an arena. The
// render thread asks only for its packet's copies, in a slot the main thread does not
// rewrite while that packet is pending (pipe_state.h); a racing read of the OTHER slot's
// bounds can at most send a copy to its own header, which answers the same. The main
// thread is the bounds' only writer, so its own reads are exact. The publish / join
// mutexes order the copies' bytes before the render thread reads them.
const InstancedAnimationState* FrozenInstancedState(const MeshInstance& mi) {
    if (!g_arenas[0].Holds(&mi) && !g_arenas[1].Holds(&mi)) return nullptr;
    // A MeshInstance copy is preceded by its header (CopyMesh).
    const unsigned char* const object = static_cast<const unsigned char*>(static_cast<const void*>(&mi));   // CAST-OK: alloc_header
    const MeshHeader* const header = static_cast<const MeshHeader*>(static_cast<const void*>(object - Round(sizeof(MeshHeader))));   // CAST-OK: alloc_header
    return header->copy == &mi ? header->frozen : nullptr;
}

void FreeSnapshots() {
    for (Arena& a : g_arenas) {
        a.Clear();
        a.storage.reset();
        a.capacity = 0;
    }
}

}  // namespace RenderPipe
}  // namespace Ext
