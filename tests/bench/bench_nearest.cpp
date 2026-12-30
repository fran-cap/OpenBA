// tests/bench/bench_nearest.cpp -- the nearest-character query: retail's walker, origin/main's, and the branch's
// position memo (GRIDPOS) against origin/main's
#include "../unit/charactergrid_nearest_test.cpp"

#include "nearest_town.h"

namespace {

struct MainPolicy {   // GridPolicy of action_pf_roots_misc.cpp at origin/main
    using Char = nearest::Character;
    static Char* Get(const nearest::Slot& s) { return s.character; }
    static const Math::Vector3& Pos(Char* c) { return c->model->pos; }
    static bool Keep(Char*, int) { return true; }
    static void Prefetch(Char* c) { __builtin_prefetch(&c->model); }
    static void PrefetchPos(Char* c) { __builtin_prefetch(&c->model->pos); }
};

constexpr float kSpread = 60.0f;   // the test's dense town: citizens within this of the centre, at 600 of them

}  // namespace

namespace nearest {

Town::Town(const bench::Shape& shape)
    : characters(shape.citizens, 0x140, shape.shuffled, 15), models(shape.citizens, 0x180, shape.shuffled, 16) {
    TGrid grid;   // the test's own linking, then copied to the 24-byte slots
    grid.worldSize = kWorldSize;
    grid.levels = kLevels;
    grid.cellHead.assign(static_cast<size_t>(LevelBase(kLevels)), -1);
    grid.cellOccupancy.assign(static_cast<size_t>(LevelBase(kLevels)), 0);
    grid.slots.resize(static_cast<size_t>(shape.citizens));
    std::mt19937 rng(17);
    const float spread = shape.scale == 1 ? kSpread : kSpread * 2;   // four times the citizens on four times the ground
    const auto place = [&] { return static_cast<float>(static_cast<int>(rng() % 20001) - 10000) / 10000.0f * spread; };
    for (int i = 0; i < shape.citizens; ++i) {
        characters.At(i)->model = models.At(i);
        models.At(i)->pos = Math::Vector3(place(), place(), 0.0f);
        TSlot& s = grid.slots[static_cast<size_t>(i)];
        s.character = nullptr;
        s.cell = CellOf(grid, models.At(i)->pos.x, models.At(i)->pos.y, kLevels - 1);
        Link(grid, i);
    }
    for (int i = 0; i < shape.citizens; ++i) {
        const TSlot& s = grid.slots[static_cast<size_t>(i)];
        slots.push_back(Slot{ characters.At(i), s.prev, s.next, s.cell, 0 });
        const Math::Vector3& pos = models.At(i)->pos;
        placed.push_back(Placed{ characters.At(i), pos.x, pos.y, pos.z, 0.25f });
        askers.push_back(i);
    }
    std::shuffle(askers.begin(), askers.end(), rng);
    askers.resize(200);
    cellHead = grid.cellHead;
    cellOccupancy = grid.cellOccupancy;
}

uint64_t QueryMain(const Town& town) {
    uint64_t hash = 0;
    for (const int asker : town.askers) {
        const Placed& at = town.placed[static_cast<size_t>(asker)];
        const float point[3] = { at.x, at.y, at.z };
        Character* const self = town.slots[static_cast<size_t>(asker)].character;
        Character* best = nullptr;
        CharGridNearest::QueryLeaves<MainPolicy>(&best, point, 0.5f, 0, &self, town.slots.data(), town.cellHead.data(),
                                                 town.cellOccupancy.data(), kWorldSize, kLevels);
        hash = bench::Mix(hash, reinterpret_cast<uintptr_t>(best));
    }
    return hash;
}

}  // namespace nearest

BENCH(nearest_query) {
    const nearest::Town town(shape);
#if BENCH_HAVE_GRIDPOS
    bench::Compare(
        "nearest: GRIDPOS against main, 200 queries", shape, [&] { return nearest::QueryMain(town); },
        [&] { return nearest::QueryGridPos(town); });
#endif
    // Retail's walker is the test's reference and reads the test's own characters: position in the character.
    bench::Arena<TChar> chars(shape.citizens, 0x140, shape.shuffled, 15);
    TGrid grid;
    grid.worldSize = nearest::kWorldSize;
    grid.levels = nearest::kLevels;
    grid.cellHead = town.cellHead;
    grid.cellOccupancy = town.cellOccupancy;
    for (int i = 0; i < shape.citizens; ++i) {
        const nearest::Slot& s = town.slots[static_cast<size_t>(i)];
        const nearest::Placed& p = town.placed[static_cast<size_t>(i)];
        chars.At(i)->pos = Math::Vector3(p.x, p.y, p.z);
        chars.At(i)->type = 0;
        grid.slots.push_back(TSlot{ chars.At(i), s.prev, s.next, s.cell });
    }
    const auto ask = [&](auto query) {
        uint64_t hash = 0;
        for (const int asker : town.askers) {
            const Math::Vector3& at = chars.At(asker)->pos;
            const float point[3] = { at.x, at.y, at.z };
            TChar* const self = chars.At(asker);
            TChar* best = nullptr;
            query(point, &self, &best);
            hash = bench::Mix(hash, reinterpret_cast<uintptr_t>(best));
        }
        return hash;
    };
    const Math::Scalar radius(0.5f);
    RefStats stats;
    bench::Compare(
        "nearest: main against retail, 200 queries", shape,
        [&] {
            return ask([&](const float* point, TChar* const* self, TChar** best) {
                RefQuery(grid, best, point, &radius, 0, self, stats);
            });
        },
        [&] {
            return ask([&](const float* point, TChar* const* self, TChar** best) {
                CharGridNearest::QueryLeaves<TPolicy>(best, point, radius.v, 0, self, grid.slots.data(),
                                                      grid.cellHead.data(), grid.cellOccupancy.data(), grid.worldSize,
                                                      grid.levels);
            });
        });
}
