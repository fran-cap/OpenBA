// tests/bench/bench_reference_slots.cpp -- CACHE_OBJECT C29: resources by saved id, tree against array
#include "../unit/reference_slots_test.cpp"

#include "bench.h"

namespace {

// A balanced tree over 1..n (the game's is an AVL tree; ids in rising order would make a list here).
void InsertMiddleFirst(Tree& tree, uint32_t low, uint32_t high) {
    if (low > high) {
        return;
    }
    const uint32_t middle = low + (high - low) / 2;
    tree.Insert(middle);
    InsertMiddleFirst(tree, low, middle - 1);
    InsertMiddleFirst(tree, middle + 1, high);
}

}  // namespace

BENCH(reference_slots) {
    Tree tree;
    const uint32_t rows = 3400u * static_cast<uint32_t>(shape.scale);
    InsertMiddleFirst(tree, 1, rows);
    RtObject::ReferenceSlots slots;
    std::vector<uint32_t> asked;
    for (uint32_t id = 1; id <= rows; ++id) {
        slots.Insert(id, tree.Insert(id));
        asked.push_back(id);
    }
    if (shape.shuffled) {
        std::mt19937 rng(29);
        std::shuffle(asked.begin(), asked.end(), rng);   // the order of the questions, not of the nodes
    }
    bench::Compare(
        "reference_slots: every saved id", shape,
        [&] {
            uint64_t sum = 0;
            for (const uint32_t id : asked) {
                sum += Object::detail::ReferenceFind(tree.root, id)->element.id;
            }
            return sum;
        },
        [&] {
            uint64_t sum = 0;
            for (const uint32_t id : asked) {
                sum += Lookup(slots, tree, id)->element.id;
            }
            return sum;
        });
}
