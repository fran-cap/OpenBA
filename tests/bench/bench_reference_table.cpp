// tests/bench/bench_reference_table.cpp -- CACHE_OBJECT C28: the save's resource rows, looked up in key order
#include "../unit/key_order_cursor_test.cpp"

#include "bench.h"

BENCH(key_order_cursor) {
    if (shape.shuffled) {
        return;   // the rows go in by random path: one layout only
    }
    Tree tree;
    std::mt19937 rng(28);
    std::vector<std::string> table;
    const int rows = 3400 * shape.scale;
    for (int i = 0; i < rows; ++i) {
        const std::string key = "Models/Buildings/" + std::to_string(rng() % 1000000u) + "_" + std::to_string(i);
        tree.Insert(key);
        if (rng() % 20 != 0) {
            table.push_back(key);   // else: a loaded row the save does not know
        }
    }
    std::sort(table.begin(), table.end(), [](const std::string& a, const std::string& b) {
        return Object::detail::FilenameLess(a.c_str(), b.c_str());
    });
    int byCursor = 0;
    bench::Compare(
        "key_order_cursor: a save's table", shape,
        [&] {
            uint64_t hash = 0;
            for (const std::string& key : table) {
                hash = bench::Mix(hash, reinterpret_cast<uintptr_t>(Object::detail::ResourceFind(tree.root, key.c_str())));
            }
            return hash;
        },
        [&] {
            uint64_t hash = 0;
            KeyOrderCursor cursor(tree.root);
            for (const std::string& key : table) {
                hash = bench::Mix(hash, reinterpret_cast<uintptr_t>(tree.Search(cursor, key.c_str(), &byCursor)));
            }
            return hash;
        });
}
