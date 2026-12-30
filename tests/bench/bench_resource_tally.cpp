// tests/bench/bench_resource_tally.cpp -- CACHE_SCHED 3: CountResources, the flag ladder against the memo
#include "../unit/resource_tally_test.cpp"

#include "bench.h"

namespace {

uint64_t HashOf(const ResourceTally::Totals& t) {
    uint64_t hash = 0;
    for (const uint32_t e : t.entry) {
        hash = bench::Mix(hash, e);
    }
    hash = bench::Mix(hash, t.stored[0]);
    hash = bench::Mix(hash, t.stored[1]);
    hash = bench::Mix(hash, t.capacity[0]);
    return bench::Mix(hash, t.capacity[1]);
}

}  // namespace

// The test's reference reads a template's flags where the item points. Retail first walks the template's
// sub-descriptions to find them, which neither side does here: the old side is too fast.
BENCH(resource_tally) {
    std::mt19937 rng(7);
    bench::Arena<Template> templates(40, 0x100, shape.shuffled, 4);
    for (int i = 0; i < templates.Size(); ++i) {
        templates.At(i)->material = true;
        templates.At(i)->weight   = 1 + static_cast<int32_t>(rng() % 50);
        templates.At(i)->flags    = 1u << (5 + rng() % 23);
    }
    bench::Arena<Storage> storages(60 * shape.scale, 0x200, shape.shuffled, 5);
    for (int i = 0; i < storages.Size(); ++i) {
        Storage* const s = storages.At(i);
        s->capacity = 5000;
        for (int k = 0; k < 20; ++k) {
            s->items.push_back({ templates.At(static_cast<int>(rng() % 40)), static_cast<int32_t>(rng() % 5000) });
        }
    }
    static ResourceTally::Memo memo;
    bench::Compare(
        "resource_tally: CountResources", shape,
        [&] {
            ResourceTally::Totals totals;
            for (int i = 0; i < storages.Size(); ++i) {
                RetailStorage(totals, *storages.At(i), true);
            }
            return HashOf(totals);
        },
        [&] {
            ResourceTally::Totals totals;
            memo.BeginCount();
            for (int i = 0; i < storages.Size(); ++i) {
                const Storage& s = *storages.At(i);
                ResourceTally::AddStorage(
                    totals, memo, static_cast<int32_t>(s.items.size()), s.capacity, true,
                    [&s](int32_t k) { return s.items[static_cast<size_t>(k)].tmpl; },
                    [&s](int32_t k) { return s.items[static_cast<size_t>(k)].count; },
                    [](const Template* t) {
                        return t != nullptr && t->material ? ResourceTally::MaterialOf(t->weight, t->flags)
                                                           : ResourceTally::kNoMaterial;
                    });
            }
            return HashOf(totals);
        });
}
