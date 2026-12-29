// ============================================================================
// tests/unit/ext_overlay_ground_test.cpp -- CACHE_EXTSCAN: the overlay's heightmap summary behind the clock
// ============================================================================
// src/ext/map_overlays/overlay_ground.h against the summary worked out every frame.
// docs/extensions/handins/CACHE_EXTSCAN.md
// ============================================================================
#include "unit.h"
#include "ext/map_overlays/overlay_ground.h"

#include <algorithm>
#include <cstdint>
#include <random>
#include <vector>

namespace {

using Ext::MapOverlays::GroundSummary;
using Ext::MapOverlays::HeightsHash;

bool IsOf(const GroundSummary& g, const std::vector<int16_t>& h, int dim) {
    const auto range = std::minmax_element(h.begin(), h.end());
    return g.heights == h.data() && g.dim == dim && g.hash == HeightsHash(h.data(), h.size()) &&
           g.low == static_cast<float>(*range.first) * (1.0f / 256.0f) &&
           g.high == static_cast<float>(*range.second) * (1.0f / 256.0f);
}

}  // namespace

UNIT_TEST(overlay_ground_equals_a_fresh_summary) {
    std::mt19937 rng(19);
    int wrong = 0;
    GroundSummary kept;
    uint64_t clock = 1;
    for (int map = 0; map < 50; ++map) {
        const int dim = 1 + static_cast<int>(rng() % 40);
        std::vector<int16_t> heights(static_cast<size_t>(dim) * static_cast<size_t>(dim));
        for (int16_t& h : heights) h = static_cast<int16_t>(rng());
        ++clock;   // a new heightmap (worldgen.cpp, geometry_serialize.cpp)
        for (int frame = 0; frame < 60; ++frame) {
            if (rng() % 5 == 0) {
                heights[rng() % heights.size()] = static_cast<int16_t>(rng());
                ++clock;
            }
            if (rng() % 10 == 0) ++clock;   // a floor: the clock moves, the heights stay
            kept.Update(heights.data(), dim, clock);
            if (!IsOf(kept, heights, dim)) ++wrong;
        }
    }
    CHECK_EQ(wrong, 0);
}

UNIT_TEST(overlay_ground_reads_a_write_made_beside_the_draw_next_time) {
    // ext.render_pipe: the clock is taken, then a step writes a height while the draw hashes.
    std::vector<int16_t> heights(25, 100);
    GroundSummary kept;
    uint64_t clock = 7;
    const uint64_t armed = clock;
    heights[3] = 900;
    ++clock;
    kept.Update(heights.data(), 5, armed);
    heights[4] = -900;
    ++clock;
    kept.Update(heights.data(), 5, clock);
    CHECK(IsOf(kept, heights, 5));
    // The same clock, the same array: the heights are not read.
    heights[5] = 32000;
    kept.Update(heights.data(), 5, clock);
    CHECK(!IsOf(kept, heights, 5));
    // A clock never handed over (0) always reads.
    kept.Update(heights.data(), 5, 0);
    CHECK(IsOf(kept, heights, 5));
}
