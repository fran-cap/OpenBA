#pragma once
// ============================================================================
// src/ext/map_overlays/overlay_ground.h -- ext.map_overlays: what the terrain draw keeps of the heightmap
// ============================================================================
// NOT RETAIL. docs/extensions/handins/CACHE_EXTSCAN.md. Standard C++ only: unit tested
// (tests/unit/ext_overlay_ground_test.cpp).
//
// The terrain picture depends on the ground through three numbers: a hash of the heightmap (the vertices are
// built again when it changes) and its lowest and highest height (what the camera's frustum can see). A
// 512 map's heightmap is 1025 x 1025 int16, 2.1 MB, so it is read only when the terrain clock
// (StillTerrain::g_epoch, moved after every heightmap write) moved, or for another array.
// ============================================================================
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace Ext {
namespace MapOverlays {

// A number that changes with any height of the heightmap (four FNV-style lanes over its 64-bit words, so the
// multiplies do not wait on one another).
inline uint64_t HeightsHash(const int16_t* heights, size_t count) {
    const unsigned char* bytes = reinterpret_cast<const unsigned char*>(heights);
    const size_t size = count * sizeof(int16_t);
    uint64_t lane[4] = {1469598103934665603ull, 1099511628211ull, 7809847782465536322ull, 14695981039346656037ull};
    size_t at = 0;
    for (; at + 32 <= size; at += 32) {
        for (int k = 0; k < 4; ++k) {
            uint64_t word = 0;
            std::memcpy(&word, bytes + at + 8 * k, sizeof(word));
            lane[k] = (lane[k] ^ word) * 1099511628211ull;
        }
    }
    for (; at < size; ++at) lane[0] = (lane[0] ^ bytes[at]) * 1099511628211ull;
    return lane[0] ^ (lane[1] * 31u) ^ (lane[2] * 961u) ^ (lane[3] * 29791u);
}

struct GroundSummary {
    const int16_t* heights = nullptr;
    int dim = 0;
    uint64_t clock = 0;   // the terrain clock before the read below; 0 = never read (the clock starts at 1)
    uint64_t hash = 0;
    float low = 0.0f;
    float high = 0.0f;

    // Current for the dim * dim heights at `from`. `now`: the terrain clock, taken before this call; a height
    // written after it was taken moves the clock past it, so the next call with the new clock reads again.
    void Update(const int16_t* from, int edge, uint64_t now) {
        if (heights == from && dim == edge && clock == now && now != 0) return;
        const size_t count = static_cast<size_t>(edge) * static_cast<size_t>(edge);
        const uint64_t fresh = HeightsHash(from, count);
        const bool same = heights == from && dim == edge && hash == fresh;
        clock = now;
        if (same) return;
        heights = from;
        dim = edge;
        hash = fresh;
        int16_t least = from[0];
        int16_t most = least;
        for (size_t i = 1; i < count; ++i) {
            least = std::min(least, from[i]);
            most = std::max(most, from[i]);
        }
        low = static_cast<float>(least) * (1.0f / 256.0f);
        high = static_cast<float>(most) * (1.0f / 256.0f);
    }
};

}  // namespace MapOverlays
}  // namespace Ext
