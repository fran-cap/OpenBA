#pragma once
// ============================================================================
// src/engine/graphics/xform_memo.h -- XFORMMEMO: instance transforms computed
// once per key per Renderer::Draw (issue #253)
// ============================================================================
//
// NOT RETAIL. Faithful perf work, SkinMemo's pattern (skin_memo.h) applied to
// Geometry slot 6. The same `SetTransform` calls in the same order with the
// same bytes, bit for bit.
//
// `MeshInstance::GetInstanceTransform` (retail 0x180101280, mesh.cpp) is a
// pure function of the instance (its transform pair, its `_nodes` or shared
// instanced pose, its mesh's triangle-list node index and its `_color`), the
// packed (level, list) argument and `t`. Inside one `Renderer::Draw`, `t` is
// `Renderer::_alphaT` for every draw and nothing writes those inputs (SkinMemo's
// census; under ext.render_pipe the packet's snapshot freezes the copies the
// render thread draws). Yet the instancing loop of DrawItemList (and its
// ext.draw_batch copy) asks for the same transform once per pass: the sun's
// shadow map, the main lists, each light, and the reflection when its level
// matches.
//
// The memo: a slot table (home slot plus a short linear probe) keyed on (Geometry*, packed, t bits),
// each key naming the 64-byte matrix the call returned. It shares SkinMemo's
// scope and epoch (`SkinMemo::Scope` around `Renderer::Draw`, or around pass 2
// under ext.render_pipe), so no entry outlives the draw it was computed in.
// Only an exact `MeshInstance` is memoised: EdgeMeshInstance, particles and
// every other Geometry keep their own virtual call. The COMPPROF=4 shadow
// (`XformMemo`) recomputes every hit with the virtual call and compares.
//
// The table is header-only and free of game types, so the unit test
// (tests/unit/xform_memo_test.cpp) drives it with a fake producer.
// ============================================================================

#include <cstdint>
#include <cstring>
#include <functional>   // std::hash<const void*>
#include <vector>

#include "math/Math.h"

namespace Graphics { class Geometry; }

namespace XformMemo {

// The kill switch. false = every instance transform is the virtual call.
inline constexpr bool kEnabled = true;

inline uint32_t Bits(float f) {
    uint32_t u;
    std::memcpy(&u, &f, 4);
    return u;
}

// `t` is not hashed: it is one value for a whole Renderer::Draw, so it would add no spread and only
// move every key to another slot each frame. The table still tells two t apart (Table::Open).
inline uint64_t HashKey(const void* geometry, int32_t packed) {
    const std::hash<const void*> ph;   // the pointer's value, with no cast
    uint64_t h = uint64_t{ ph(geometry) } * 0x9E3779B97F4A7C15ull;
    h ^= uint64_t{ static_cast<uint32_t>(packed) } * 0xBF58476D1CE4E5B9ull;
    h ^= h >> 31;
    return h * 0x9E3779B97F4A7C15ull;
}

// Two arrays (docs/extensions/handins/CACHE_MEMO.md):
//   * the INDEX, a fixed slot table with a short linear probe: 16 bytes per
//     slot, the key and the stamp of its matrix. A key's HOME slot is the
//     hash's top kSlotBits bits and it lives in one of the kProbe slots from
//     there (wrapping);
//   * the POOL, the 64-byte matrices, one cache line each, appended in the
//     order they are first asked for. Each generation refills it from the
//     front, so it is written, and by a later pass mostly read, forwards.
//
// A GENERATION is one (scope epoch, t). `_base` is the stamp of its first
// matrix and a slot is live only when its stamp is one of the `_used` handed out
// since, so opening a generation empties the table with no clear. Nothing is
// removed inside a generation, so a live key always sits ahead of the first
// non-live slot of its window and a lookup stops there. A miss fills that first
// non-live slot; only when all kProbe are live does it EVICT the home slot's
// key and take over its matrix (the next request for the evicted key
// recomputes; counted), so the pool never holds more than kSlots matrices.
//
// Sized to hold a far-zoom forest's distinct keys per Renderer::Draw with few
// evictions (the measurements: docs/android/I253_RENDER.md).
inline constexpr int32_t kSlotBits = 15;
inline constexpr int32_t kSlots    = 1 << kSlotBits;
inline constexpr int32_t kProbe    = 8;
inline constexpr size_t  kPoolStart = 4096;   // matrices; doubles when a generation needs more

class Table {
public:
    struct Slot {
        const void* geometry;
        int32_t     packed;
        uint32_t    stamp;   // 0 = never filled
    };
    static_assert(sizeof(void*) != 8 || sizeof(Slot) == 16, "four slots to a cache line");
    struct alignas(64) PoolEntry {
        Math::Matrix m;
    };

    Table() = default;
    // The unit test starts just below the stamps' wrap.
    explicit Table(uint32_t firstStamp) : _base(firstStamp) {}

    int32_t SlotOf(uint64_t h) const { return static_cast<int32_t>(h >> (64 - kSlotBits)); }

    // Before Find / Claim: the scope and t they answer for. Any change of either empties the table.
    void Open(uint64_t epoch, uint32_t t) {
        if (epoch == _epoch && t == _t) return;
        NewGeneration(epoch, t);
    }

    // The stored matrix when the key is live in the open generation in the probe
    // window of `home`, else nullptr with `*place` = the slot a miss claims (the
    // window's first slot that is not live, or `home` when all kProbe are live)
    // and `*evicts` = whether claiming it drops another live key.
    const Math::Matrix* Find(int32_t home, const void* geometry, int32_t packed,
                             int32_t* place, bool* evicts) const {
        *place = home;
        *evicts = false;
        if (_slots.empty()) return nullptr;
        for (int32_t k = 0; k < kProbe; ++k) {
            const int32_t s = (home + k) & (kSlots - 1);
            const Slot& slot = _slots[static_cast<size_t>(s)];
            const uint32_t at = slot.stamp - _base;
            if (at >= _used) {
                *place = s;
                return nullptr;
            }
            if (slot.geometry == geometry && slot.packed == packed) return &_pool[at].m;
        }
        *evicts = true;
        return nullptr;
    }
    // A hint for a later Find of a key with this home slot.
    void Prefetch(int32_t home) const {
        if (!_slots.empty()) __builtin_prefetch(&_slots[static_cast<size_t>(home)]);
    }
    // Claim slot `s` for the key; returns its matrix for the producer to fill
    // (valid until the next Claim, which may grow the pool).
    Math::Matrix* Claim(int32_t s, const void* geometry, int32_t packed) {
        if (_slots.empty()) {
            _slots.assign(static_cast<size_t>(kSlots), Slot{});
            _pool.resize(kPoolStart);
        }
        Slot& slot = _slots[static_cast<size_t>(s)];
        uint32_t at = slot.stamp - _base;
        if (at >= _used) {   // not live: the next matrix of the pool
            at = _used++;
            if (at >= _pool.size()) _pool.resize(_pool.size() * 2);
        }
        slot.geometry = geometry;
        slot.packed = packed;
        slot.stamp = _base + at;
        return &_pool[at].m;
    }

private:
    void NewGeneration(uint64_t epoch, uint32_t t) {
        _epoch = epoch;
        _t = t;
        _base += _used;
        _used = 0;
        // The stamps are 32 bits: before one could pass the end, forget them all and start again.
        if (_base > UINT32_MAX - static_cast<uint32_t>(kSlots)) {
            for (Slot& slot : _slots) slot.stamp = 0;
            _base = 1;
        }
    }

    std::vector<Slot>      _slots;
    std::vector<PoolEntry> _pool;
    uint64_t _epoch = 0;   // SkinMemo's epochs start at 1
    uint32_t _t = 0;
    uint32_t _base = 1;
    uint32_t _used = 0;
};

inline Table g_table;

// ext.draw_batch's hint for the index slot of the item kIndexAhead places on. ARM only: with 256 KB of
// L2 (Galaxy S10) the first load of nearly every Find went to memory. A desktop build does not compile it.
#if defined(__aarch64__)
inline constexpr bool kPrefetchIndex = true;
#else
inline constexpr bool kPrefetchIndex = false;
#endif
inline constexpr int64_t kIndexAhead = 8;

inline void PrefetchIndex(const void* geometry, int32_t packed) {
    g_table.Prefetch(g_table.SlotOf(HashKey(geometry, packed)));
}

// The instancing loops' hint, for the item kInputAhead places on (it never faults and changes
// nothing): the lines of a MeshInstance a miss reads (0x120 bytes, Mesh.h), that is the vptr, the
// transform pair, _mesh / _animation / _nodes and _color. Asking the memo first whether they will be
// needed measured slower than fetching them (docs/extensions/handins/CACHE_MEMO.md).
inline constexpr int64_t kInputAhead = 4;

inline void PrefetchInputs(const void* geometry) {
    const char* const ahead = static_cast<const char*>(geometry);
    __builtin_prefetch(ahead);
    __builtin_prefetch(ahead + 0x80);
    __builtin_prefetch(ahead + 0xc0);
    __builtin_prefetch(ahead + 0x100);
}

// ---- counters (the drawing thread; always counted, cheap) -------------------
inline uint64_t g_calls = 0;       // MeshInstance transform requests inside a scope
inline uint64_t g_hits = 0;
inline uint64_t g_misses = 0;      // = distinct keys per scope, summed (less evictions' repeats)
inline uint64_t g_evictions = 0;   // a miss that overwrote another live key's slot
inline uint64_t g_declines = 0;    // outside a scope, or not an exact MeshInstance

// Set by the stress harness (src/diag/stress_harness.cpp) at
// BANISHED_STRESS_COMPPROF=4. Never otherwise; the engine does not include the harness.
inline int  g_verify = 0;
inline void (*g_report)(bool ok, long long detail) = nullptr;

// The memo's entry, in place of `geometry.GetInstanceTransform(scratch, packed, t)`.
// Returns the matrix to hand to SetTransform: a slot's on a hit or a miss, or
// `scratch` (filled by the virtual call) when it declines or verifies. The
// pointer is valid until the next call.
const Math::Matrix* Transform(const Graphics::Geometry& geometry, int32_t packed, float t,
                              Math::Matrix* scratch);

}  // namespace XformMemo
