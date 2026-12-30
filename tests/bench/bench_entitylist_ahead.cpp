// tests/bench/bench_entitylist_ahead.cpp -- CACHE_SCHED 2: the bucket round robin with its prefetch look-ahead
#include "../unit/entitylist_ahead_test.cpp"

#include "bench.h"

namespace {

// Stand-ins with the game's shapes: an entity, its component array, components of 48 to 1216 bytes.
struct FakeEntity {
    uint8_t   head[0x40];
    void*     components;
    int32_t   count;
    int32_t   pad;
    uint8_t   tail[0x40];
};

struct FakeWorld {
    std::vector<uint8_t>     bytes;
    std::vector<FakeEntity*> entities;   // the bucket's order
};

void Build(FakeWorld& world, const bench::Shape& shape) {
    static const int kSizes[8] = { 48, 80, 128, 208, 320, 480, 800, 1216 };
    std::mt19937 rng(17);
    std::vector<int> counts;
    std::vector<int> sizes;
    std::vector<size_t> offsets;
    size_t at = 64;
    for (int i = 0; i < shape.entities; ++i) {
        const int count = 3 + static_cast<int>(rng() % 4);
        counts.push_back(count);
        offsets.push_back(at);
        at += sizeof(FakeEntity) + 16 + static_cast<size_t>(count) * 8 + 8;
        for (int k = 0; k < count; ++k) {
            const int size = kSizes[rng() % 8];
            sizes.push_back(size);
            offsets.push_back(at);
            at += static_cast<size_t>(size) + 16;
        }
    }
    world.bytes.assign(at + 64, 0);
    size_t next = 0;
    for (int i = 0; i < shape.entities; ++i) {
        FakeEntity* const e = reinterpret_cast<FakeEntity*>(world.bytes.data() + ((offsets[next++] + 15) & ~size_t{ 15 }));
        void** const list = reinterpret_cast<void**>(e + 1);
        e->components = list;
        e->count = counts[static_cast<size_t>(i)];
        for (int k = 0; k < e->count; ++k) {
            list[k] = world.bytes.data() + ((offsets[next++] + 15) & ~size_t{ 15 });
        }
        world.entities.push_back(e);
    }
    if (shape.shuffled) {
        std::shuffle(world.entities.begin(), world.entities.end(), rng);
    }
}

// What a visit reads: the entity, its list, the first and the 64th byte of each component. `work` is
// the arithmetic of the ticks themselves.
uint64_t VisitEntity(FakeEntity* e, int work) {
    uint64_t sum = e->head[0];
    void* const* const list = static_cast<void* const*>(e->components);
    for (int k = 0; k < e->count; ++k) {
        uint8_t* const c = static_cast<uint8_t*>(list[k]);
        sum += c[0] + c[0x2F];
        for (int w = 0; w < work; ++w) {
            sum = sum * 6364136223846793005ull + 1442695040888963407ull;
        }
        c[8] = static_cast<uint8_t>(sum >> 56);
    }
    return sum;
}

}  // namespace

// One step: 80 visits, the round robin's quota. A lap is hundreds of steps, so an entity is cold when its turn comes.
BENCH(entitylist_ahead) {
    FakeWorld world;
    Build(world, shape);
    const auto size = [&world] { return static_cast<int32_t>(world.entities.size()); };
    for (const int work : { 0, 25 }) {   // 25 steps per component: about 0.15 us per entity
        int32_t cursor[2] = { 0, shape.entities / 2 };
        bench::Compare(
            work == 0 ? "entitylist_ahead: 80 visits, empty ticks" : "entitylist_ahead: 80 visits, ticks of arithmetic", shape,
            [&] {
                uint64_t sum = 0;
                cursor[0] = EntityListBucket::RoundRobin(size, cursor[0], 80, [&](int64_t idx) {
                    sum += VisitEntity(world.entities[static_cast<size_t>(idx)], work);
                });
                return bench::Keep(sum);
            },
            [&] {
                uint64_t sum = 0;
                cursor[1] = EntityListBucket::RoundRobinAhead(
                    size, cursor[1], 80,
                    [&](int64_t idx) { sum += VisitEntity(world.entities[static_cast<size_t>(idx)], work); },
                    [&](int64_t idx, int32_t stage) __attribute__((always_inline)) {   // BucketPrefetchStage, entitylist.cpp
                        const FakeEntity* const e = world.entities[static_cast<size_t>(idx)];
                        if (stage == 0) {
                            __builtin_prefetch(e->head);
                            __builtin_prefetch(&e->components);
                            return;
                        }
                        void* const* const list = static_cast<void* const*>(e->components);
                        if (stage == 1) {
                            __builtin_prefetch(list);
                            return;
                        }
                        for (int32_t k = 0; k < e->count; ++k) {
                            const char* const c = static_cast<const char*>(list[k]);
                            __builtin_prefetch(c);
                            __builtin_prefetch(c + 0x3F);
                        }
                    });
                return bench::Keep(sum);
            });
    }
}
