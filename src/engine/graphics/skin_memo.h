#pragma once
// ============================================================================
// src/engine/graphics/skin_memo.h -- SKINMEMO: bone matrices computed once per
// key per Renderer::Draw
// ============================================================================
//
// NOT RETAIL. Faithful perf work (docs/extensions/handins/SKINMEMO.md). The
// same `SetBones` calls in the same order with the same bytes, bit for bit.
//
// `MeshInstance::GetBones` (retail 0x180100070) is a pure function of:
//   * the pose array it picks (`interp`: the instance's `_nodes` or, when
//     `_animation._instanced`, the shared AnimationManager state the last
//     layer's handle names) and the first `count` records in it,
//   * the mesh's node array (`count` = its size, and each node's `_bind`),
//   * `_animation._instanced` (which picks an IDENTITY root and ignores the
//     caller's root), the caller's root Transform when not instanced, and `t`.
// It writes only `out[0 .. count)`. Inside one `Renderer::Draw`, `t` is
// `Renderer::_alphaT` for every draw, and nothing writes a pose array, a mesh's
// node array or the AnimationManager (census: hand-in section 1.3). Yet the
// renderer asks for the same bones several times: once per triangle list,
// once per pass (the sun's shadow map, then DrawLight per light and list), and
// once per instanced batch of trees that share one baked state.
//
// The memo: a fixed slot table keyed on every input above BY IDENTITY AND BITS
// (pointers to the two arrays, count, instanced, root bits, t bits), each slot
// naming its key's `count` matrices. It is valid only inside one scope
// (`BeginScope` / `EndScope` around `Renderer::Draw`): both bump the epoch, so
// no entry outlives the draw it was computed in. Outside a scope every call is
// retail's path. A key never stands for different bytes inside a scope because
// no input is written there; that claim is the census, and the COMPPROF=4
// shadow (`SkinBones`) recomputes every hit with the faithful body.
//
// The table is header-only and free of game types, so the unit test
// (tests/unit/skin_memo_test.cpp) drives them with a fake producer.
// ============================================================================

#include <cstdint>
#include <cstring>
#include <functional>   // std::hash<const void*>
#include <memory>
#include <vector>

#include "math/Math.h"

namespace Graphics { class MeshInstance; }

namespace SkinMemo {

// The kill switch. false = every skinned draw runs retail's path (the zeroed
// stack buffer, GetBones, SetBones).
inline constexpr bool kEnabled = true;

// Everything GetBones reads, by identity and bits. 56 bytes, no padding.
struct Key {
    const void* interp;      // the pose array GetBones picks
    const void* binds;       // mesh->GetNodes()._data
    int32_t     count;       // mesh->GetNodes()._size
    uint32_t    instanced;   // _animation._instanced (0 / 1)
    uint32_t    t;           // the float's bits
    uint32_t    root[7];     // the root Transform's bits; all 0 when instanced (ignored there)
};
static_assert(sizeof(Key) == 56, "SkinMemo::Key has no padding");

inline uint32_t Bits(float f) { uint32_t u; std::memcpy(&u, &f, 4); return u; }

inline bool SameKey(const Key& a, const Key& b) { return std::memcmp(&a, &b, sizeof(Key)) == 0; }

inline uint64_t HashKey(const Key& k) {
    const std::hash<const void*> ph;   // the pointer's value, with no cast
    uint64_t h = uint64_t{ ph(k.interp) } * 0x9E3779B97F4A7C15ull;
    h ^= uint64_t{ ph(k.binds) } + 0x7F4A7C159E3779B9ull + (h << 6) + (h >> 2);
    // `t` is one value for a whole Renderer::Draw: hashed, it would only move every key each frame.
    // SameKey still compares it.
    for (int i = 0; i < 7; ++i) h = (h ^ k.root[i]) * 0x94D049BB133111EBull;
    return h ^ (h >> 29);
}

// A fixed key table with a short linear probe, one cache line per slot, and
// the matrices apart from it in a BUMP buffer (docs/extensions/handins/
// CACHE_MEMO.md): each miss takes exactly its `count` matrices from the front
// of what is left, and a new scope starts at the front again, so every frame
// writes the same few hundred KB. The buffer grows by whole chunks that never
// move: a caller holds the pointer until SetBones has copied it.
//
// A slot is live only when its scope is the open one, so a scope change empties
// the table with no clear. Nothing is removed inside a scope, so a lookup stops
// at the first slot that is not live, and a miss fills it. When all kProbe are
// live the new key is not kept: its bones go to a spill buffer that serves until
// the next request, and asking again recomputes them (counted). So the buffer
// never holds more than kSlots regions. All of it is allocated on first use.
inline constexpr int32_t kSlots    = 2048;   // power of two
inline constexpr int32_t kProbe    = 8;
inline constexpr int32_t kMaxBones = 48;     // the larger caller buffer (Draw / EdgeMeshInstance::Draw)
inline constexpr int32_t kChunkBones = 2048;   // matrices per chunk of the buffer (128 KB)

class Table {
public:
    struct alignas(64) Slot {
        Key      key;
        uint32_t scope;   // 0 = never filled
        int32_t  bones;   // the region's first matrix: chunk * kChunkBones + offset
    };
    static_assert(sizeof(Slot) == 64, "one cache line");

    Table() = default;
    // The unit test starts just below the scope numbers' wrap.
    explicit Table(uint32_t lastScope) : _scope(lastScope) {}

    int32_t SlotOf(uint64_t h) const { return (int32_t)(h & (uint64_t)(kSlots - 1)); }

    // Before Find / Claim: the epoch they answer for. A change empties the table.
    void Open(uint64_t epoch) {
        if (epoch == _epoch) return;
        _epoch = epoch;
        _chunk = 0;
        _used = 0;
        if (++_scope == 0) {   // the 32-bit scope number wrapped: forget every older one
            for (Slot& slot : _slots) slot.scope = 0;
            _scope = 1;
        }
    }

    // The stored matrices when `k` is live in the probe window of `home`, else nullptr with `*place` =
    // the slot Claim fills: the window's first one that is not live, or -1 when all kProbe are.
    const Math::Matrix* Find(int32_t home, const Key& k, int32_t* place) const {
        *place = home;
        if (_slots.empty()) return nullptr;
        for (int32_t i = 0; i < kProbe; ++i) {
            const int32_t s = (home + i) & (kSlots - 1);
            const Slot& slot = _slots[(size_t)s];
            if (slot.scope != _scope) {
                *place = s;
                return nullptr;
            }
            if (SameKey(slot.key, k)) return &_chunks[(size_t)(slot.bones / kChunkBones)][slot.bones % kChunkBones];
        }
        *place = -1;
        return nullptr;
    }
    // Claim slot `s` (Find's `*place`) for `k`; returns its `k.count` matrices for the producer to fill.
    // `k.count` is 1 to kMaxBones.
    Math::Matrix* Claim(int32_t s, const Key& k) {
        if (_slots.empty()) _slots.assign((size_t)kSlots, Slot{ Key{}, 0, 0 });
        if (s < 0) {
            if (!_spill) _spill = std::make_unique<Math::Matrix[]>((size_t)kMaxBones);
            return _spill.get();
        }
        if (_used + k.count > kChunkBones) {
            ++_chunk;
            _used = 0;
        }
        if ((size_t)_chunk >= _chunks.size()) {
            _chunks.push_back(std::make_unique<Math::Matrix[]>((size_t)kChunkBones));
        }
        _slots[(size_t)s] = Slot{ k, _scope, _chunk * kChunkBones + _used };
        Math::Matrix* const out = &_chunks[(size_t)_chunk][_used];
        _used += k.count;
        return out;
    }

private:
    std::vector<Slot> _slots;
    std::vector<std::unique_ptr<Math::Matrix[]>> _chunks;
    std::unique_ptr<Math::Matrix[]> _spill;
    uint64_t _epoch = 0;   // g_epoch starts at 1
    uint32_t _scope = 0;
    int32_t  _chunk = 0;   // the chunk being filled
    int32_t  _used = 0;    // matrices handed out of it
};

// The scope state (main thread only: every Renderer::Draw runs on the thread
// that owns the Video::Context).
inline uint64_t g_epoch = 1;   // bumped at every BeginScope and EndScope; never 0
inline int      g_depth = 0;   // > 0 inside a Renderer::Draw
inline uint64_t g_scopes = 0;  // Renderer::Draw scopes opened
inline Table    g_table;

inline void BeginScope() { ++g_depth; ++g_epoch; ++g_scopes; }
inline void EndScope()   { --g_depth; ++g_epoch; }

// The RAII form Renderer::Draw holds for its whole body.
struct Scope {
    Scope()  { if constexpr (kEnabled) BeginScope(); }
    ~Scope() { if constexpr (kEnabled) EndScope(); }
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
};

// ---- counters (main thread; always counted, cheap) and the profile ---------
inline uint64_t g_calls = 0;           // skinned bone requests inside a scope
inline uint64_t g_callsInstanced = 0;
inline uint64_t g_hits = 0;
inline uint64_t g_hitsInstanced = 0;
inline uint64_t g_misses = 0;          // = distinct keys per scope, summed
inline uint64_t g_missesInstanced = 0; // distinct shared (instanced) keys
inline uint64_t g_declines = 0;        // outside a scope, count <= 0 or above the caller's buffer
inline uint64_t g_evictions = 0;       // a miss whose probe window was full: computed, not kept
inline uint64_t g_bonesComputed = 0;
inline uint64_t g_bonesSaved = 0;
// Candidate 2's census (only under g_prof, unique misses): pose arrays whose every
// node has `_previous` bit-identical to `_current` (NOT exploitable: section 2.2).
inline uint64_t g_stillUnique = 0;
// RDTSC ticks, only under g_prof.
inline uint64_t g_missTicks = 0;
inline uint64_t g_hitTicks = 0;

// Set by the stress harness (src/diag/stress_harness.cpp): g_prof at
// BANISHED_STRESS_COMPPROF >= 1, g_verify + g_report at 4. Never otherwise; the
// engine does not include the harness.
inline int  g_prof = 0;
inline int  g_verify = 0;
inline void (*g_report)(bool ok, long long detail) = nullptr;

// The memo's entry. Returns the matrices to hand to SetBones and their count, or
// nullptr to decline (the caller then runs retail's arm). `capacity` is the
// caller's stack buffer: a count above it overflows that buffer in retail, so
// it declines and keeps retail's behaviour.
const Math::Matrix* Bones(const Graphics::MeshInstance& src, float t,
                          const Math::Transform& root, int32_t capacity, int32_t* countOut);

}  // namespace SkinMemo
