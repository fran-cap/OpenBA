// tests/bench/bench_type_rows.cpp -- CACHE_OBJECT C27: one type's resources, walk against list
#include "../unit/type_rows_test.cpp"

#include "bench.h"

namespace {

// Rows go in by random path, so the tree is a random one and its nodes lie in no key order: the
// "in order" and "shuffled" rows of this kernel are the same table.
void FillTable(Table& table, int rows) {
    std::mt19937 rng(27);
    for (int i = 0; table.nodes.size() < static_cast<size_t>(rows); ++i) {
        const std::string path = "Models/" + std::to_string(rng() % 1000000u) + "_" + std::to_string(i) + ".rsc:resource";
        table.Insert(path, rng() % 50 == 0 ? 9 : 1 + rng() % 7);   // one row in fifty is of the asked type
    }
}

template <class Next>
uint64_t Enumerate(Next next) {
    uint64_t hash = 0;
    const Object::External* at = next(nullptr);
    while (at != nullptr) {
        hash = bench::Mix(hash, reinterpret_cast<uintptr_t>(at));
        at = next(at);
    }
    return hash;
}

}  // namespace

BENCH(type_rows) {
    if (shape.shuffled) {
        return;
    }
    Table table;
    FillTable(table, 3400 * shape.scale);
    int listed = 0;
    const auto retail = [&] { return Enumerate([&](const Object::External* prev) { return table.Retail(9, prev); }); };
    const auto rows = [&] { return Enumerate([&](const Object::External* prev) { return table.Find(9, prev, &listed); }); };
    bench::Compare("type_rows: FindNext, a kept list", shape, retail, rows);
    bench::Compare(
        "type_rows: FindNext after a change", shape,
        [&] {
            table.Insert("zz.rsc:resource", 1);
            table.EraseAt(table.nodes.size() - 1);
        },
        retail, rows);
}
