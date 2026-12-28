#pragma once
// ============================================================================
// src/game/Component/relocation_scan.h -- the residence re-balancer's search
// ============================================================================
// NOT RETAIL, the same choice by proof (docs/extensions/handins/CACHE_ASSIGN.md).
//
// Retail's PathGraph::ReassignWorkers (0x1400d62a0, citizen_reassign_workers.cpp) asks
// Entity_ReassignCost_6c60 (0x1400d6c60) for every occupied x empty residence. Each ask finds the
// empty residence's cell and each worker's workplace cell again, and they do not change while one
// occupied residence is weighed. Nearest takes both as arrays.
//
// THE DRAWS. EntityAnchorCell (0x140087fb0) draws one random number for a workplace with several
// nodes and throws it away. Those draws move the town's random state, so they are kept: one per
// such worker per destination, in the workers' order, for unreachable workplaces too. The caller
// finds the cells with EntityAnchorCell itself, which makes the first destination's draws; Nearest
// makes the others'. Neither the walk test nor the distance draws, so where the first
// destination's draws fall among them cannot be seen.
//
// Pure: standard C++ only (tests/unit/relocation_scan_test.cpp).
// ============================================================================
#include <cstddef>
#include <cstdint>

namespace RelocationScan {

// A worker that counts (adult, not at school, employed, no laborer).
struct Worker {
    uint32_t cell;    // its workplace's anchor cell
    uint32_t nodes;   // the workplace's node count; EntityAnchorCell draws Rand(nodes) above 1
};

// The first of `targets` (destination cells in retail's order) with the least summed distance
// below `threshold`, or -1. `draw(nodes)`, `reachable(target, cell)` and `distance(target, cell)`
// are the town's Random::Rand, Map::ValidateCell and Map::CalcDistance.
template <class Draw, class Reachable, class Distance>
int32_t Nearest(const Worker* workers, size_t workerCount, const uint32_t* targets, size_t targetCount,
                int32_t threshold, Draw&& draw, Reachable&& reachable, Distance&& distance) {
    int32_t best = -1;
    for (size_t t = 0; t < targetCount; ++t) {
        const uint32_t target = targets[t];
        uint32_t total = 0;
        for (size_t w = 0; w < workerCount; ++w) {
            const Worker& worker = workers[w];
            if (t != 0 && worker.nodes > 1) draw(worker.nodes);
            if (reachable(target, worker.cell)) {
                total += static_cast<uint32_t>(distance(target, worker.cell));
            }
        }
        if (static_cast<int32_t>(total) < threshold) {
            threshold = static_cast<int32_t>(total);
            best = static_cast<int32_t>(t);
        }
    }
    return best;
}

}  // namespace RelocationScan
