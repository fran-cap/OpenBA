// tests/bench/bench_nearest_gridpos.cpp -- the nearest-character query of perf/misscensus-charactergrid (4ce500e39)
//
// The branch's src/game/Component/charactergrid_nearest.h is taken from git at configure time (bench.cmake) and
// compiled under another namespace name, so that it can stand beside origin/main's in one executable.
#include "nearest_town.h"

#define CharGridNearest CharGridNearestGridPos
#include "charactergrid_nearest_gridpos.h"
#undef CharGridNearest

namespace {

struct GridPosPolicy {   // GridPolicy of action_pf_roots_misc.cpp on the branch
    using Char = nearest::Character;
    static inline const nearest::Placed* s_placed = nullptr;
    static Char* Get(const nearest::Slot& s) { return s.character; }
    static const float* Pos(const Char*, int slot) { return &s_placed[slot].x; }
    static bool Keep(Char*, int) { return true; }
};

}  // namespace

uint64_t nearest::QueryGridPos(const Town& town) {
    GridPosPolicy::s_placed = town.placed.data();
    uint64_t hash = 0;
    for (const int asker : town.askers) {
        const Placed& at = town.placed[static_cast<size_t>(asker)];
        const float point[3] = { at.x, at.y, at.z };
        Character* const self = town.slots[static_cast<size_t>(asker)].character;
        Character* best = nullptr;
        CharGridNearestGridPos::QueryLeaves<GridPosPolicy>(&best, point, 0.5f, 0, &self, town.slots.data(),
                                                           town.cellHead.data(), town.cellOccupancy.data(), kWorldSize,
                                                           kLevels);
        hash = bench::Mix(hash, reinterpret_cast<uintptr_t>(best));
    }
    return hash;
}
