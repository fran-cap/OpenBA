// tests/bench/bench_draw_gather.cpp -- DIRTYSET: the scene's Clean, every node against the marked ones
#include "../unit/ext_draw_gather_test.cpp"

#include "bench.h"

// One frame: 1% of the geometries moved since the last Clean. A geometry keeps a second dirty bit for one more
// Clean, so the marked side visits each moved one twice, as in the game.
BENCH(draw_gather) {
    constexpr int kRow = 2;
    const int count = shape.entities;
    bench::Arena<ModelGeo>   a(count, 0x180, shape.shuffled, 12);
    bench::Arena<TrackedGeo> b(count, 0x180, shape.shuffled, 12);
    std::vector<ModelGeo*>   full;
    std::vector<TrackedGeo*> part;
    for (int i = 0; i < count; ++i) {
        std::memcpy(a.At(i)->local, kBox0, sizeof(kBox0));
        std::memcpy(b.At(i)->local, kBox0, sizeof(kBox0));
        SceneDirtyTable::Reserve(kRow, static_cast<uint32_t>(i));
        b.At(i)->handle = SceneDirtyTable::Handle(kRow, static_cast<uint32_t>(i));
        full.push_back(a.At(i));
        part.push_back(b.At(i));
    }
    std::mt19937 rng(42);
    float x = 0.0f;
    std::vector<int32_t> ids;
    bench::Compare(
        "draw_gather: a frame's Clean", shape,
        [&](int side) {   // the moves of one frame, in the scene that is cleaned next
            x += 1.0f;
            for (int i = 0; i < count / 100; ++i) {
                const size_t k = rng() % static_cast<size_t>(count);
                if (side == 0) {
                    full[k]->SetTransform(x);
                    continue;
                }
                const uint32_t before = part[k]->dirty;
                part[k]->SetTransform(x);
                part[k]->Raised(before);
            }
        },
        [&] {
            uint64_t changed = 0;
            for (ModelGeo* g : full) {
                if (g != nullptr && g->dirty != 0) {
                    changed += g->Clean();
                }
            }
            return bench::Keep(changed);
        },
        [&] {
            uint64_t changed = 0;
            ids.clear();
            SceneDirtyTable::Collect(kRow, count, ids);
            for (const int32_t i : ids) {
                TrackedGeo* const g = part[static_cast<size_t>(i)];
                SceneDirtyTable::Unmark(kRow, static_cast<uint32_t>(i));
                if (g->dirty != 0) {
                    changed += g->Clean();
                }
                if (g->dirty != 0) {
                    SceneDirtyTable::Mark(g->handle);
                }
            }
            return bench::Keep(changed);
        });
}
