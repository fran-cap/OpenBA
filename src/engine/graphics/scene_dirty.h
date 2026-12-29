#pragma once
// ============================================================================
// src/engine/graphics/scene_dirty.h -- NOT RETAIL: which grid nodes need a Clean
// (ext.draw_gather, docs/extensions/handins/DRAWGATHER.md section 11)
// ============================================================================
// Retail's Scene::Clean reads `_dirtyFlags` of every live node's Geometry: one
// scattered cache line per scene object per frame, nearly all of them clean. This
// keeps one byte per node id in a dense table, so ext.draw_gather's Clean finds the
// nodes to visit without touching the others.
//
// THE INVARIANT, for a table its owner calls complete:
//     a live node whose Geometry has `_dirtyFlags != 0` is marked.
// The reverse does not hold and need not: a visit makes retail's own test, so a
// spurious mark (a stale handle, a dead node) costs one read and changes nothing.
//
//   * Geometry::MarkDirty is the only way code outside Geometry::Clean raises a
//     dirty bit. It also marks the node the geometry's handle names.
//   * The handle (Geometry +0x14, a hole retail never writes) is given to a
//     geometry when a Clean visits its node. 0 = no node, nothing to mark.
//   * A geometry new to a node has no handle for it yet. Scene::AddObject logs the
//     node (scene_ext.h) and the drain of that log marks it.
//   * A mark stays until a visit leaves `_dirtyFlags == 0`: Geometry::Clean needs a
//     second call to roll the previous transform and box.
//
// A chunk is never freed or moved, so Mark can never write through a dangling
// pointer, whatever thread it runs on and however old the handle is.
// ============================================================================

#include <cstdint>
#include <cstring>
#include <vector>

namespace Graphics {

class SceneDirtyTable {
public:
    static constexpr int      kScenes     = 4;
    static constexpr uint32_t kIdBits     = 21;                    // two million nodes a scene
    static constexpr uint32_t kMaxId      = 1u << kIdBits;
    static constexpr uint32_t kChunkBits  = 16;
    static constexpr uint32_t kChunkSize  = 1u << kChunkBits;
    static constexpr uint32_t kChunkCount = kMaxId >> kChunkBits;

    static uint32_t Handle(int scene, uint32_t id) {
        return (static_cast<uint32_t>(scene + 1) << kIdBits) | id;
    }

    // Marks the node `handle` names. `handle` is not 0. Any thread.
    static void Mark(uint32_t handle) {
        const uint32_t scene = (handle >> kIdBits) - 1u;
        const uint32_t id    = handle & (kMaxId - 1u);
        if (scene >= static_cast<uint32_t>(kScenes)) return;
        uint8_t* const chunk = __atomic_load_n(&_chunks[scene][id >> kChunkBits], __ATOMIC_ACQUIRE);
        if (chunk != nullptr) __atomic_store_n(&chunk[id & (kChunkSize - 1u)], uint8_t{1}, __ATOMIC_RELAXED);
    }

    // The rest is the owner's: main thread only.

    // Gives node `id` a byte. False when the id is past the table: the scene cannot be tracked.
    static bool Reserve(int scene, uint32_t id) {
        if (id >= kMaxId) return false;
        uint8_t*& slot = _chunks[scene][id >> kChunkBits];
        if (slot == nullptr) __atomic_store_n(&slot, new uint8_t[kChunkSize](), __ATOMIC_RELEASE);
        return true;
    }

    static void Unmark(int scene, uint32_t id) {
        uint8_t* const chunk = _chunks[scene][id >> kChunkBits];
        if (chunk != nullptr) __atomic_store_n(&chunk[id & (kChunkSize - 1u)], uint8_t{0}, __ATOMIC_RELAXED);
    }

    static bool Marked(int scene, uint32_t id) {
        if (id >= kMaxId) return false;
        const uint8_t* const chunk = _chunks[scene][id >> kChunkBits];
        return chunk != nullptr && chunk[id & (kChunkSize - 1u)] != 0;
    }

    // Appends every marked id below `count`, ascending (retail's visiting order).
    static void Collect(int scene, int32_t count, std::vector<int32_t>& out) {
        for (int32_t base = 0; base < count; base += static_cast<int32_t>(kChunkSize)) {
            const uint32_t index = static_cast<uint32_t>(base) >> kChunkBits;
            if (index >= kChunkCount) return;
            const uint8_t* const chunk = _chunks[scene][index];
            if (chunk == nullptr) continue;
            const int32_t left = count - base;
            const int32_t n = left < static_cast<int32_t>(kChunkSize) ? left : static_cast<int32_t>(kChunkSize);
            for (int32_t i = 0; i < n; i += 8) {
                uint64_t eight;                       // a chunk is a multiple of 8 bytes long
                std::memcpy(&eight, chunk + i, sizeof(eight));
                if (eight == 0) continue;
                for (int32_t k = i; k < i + 8 && k < n; ++k)
                    if (chunk[k] != 0) out.push_back(base + k);
            }
        }
    }

private:
    static inline uint8_t* _chunks[kScenes][kChunkCount] = {};
};

}  // namespace Graphics
