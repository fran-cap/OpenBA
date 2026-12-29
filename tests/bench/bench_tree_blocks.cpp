// tests/bench/bench_tree_blocks.cpp -- CACHE_EXTSCAN C18: the falling leaves' trees, a sixteenth of the map a call
#include "../unit/ext_tree_blocks_test.cpp"

#include "bench.h"

// The test's walk reads its flags in the entity; the game's searches the entity's components for them, so the
// old side is too fast here.
BENCH(tree_blocks) {
    CellStamp::Invalidate();
    std::mt19937 rng(18);
    const int size = shape.mapSize;
    const int count = size * size;
    bench::Arena<Thing> things(shape.entities, 0x200, shape.shuffled, 14);
    std::vector<Cell> cells(static_cast<size_t>(count));
    std::vector<int> places;
    for (int i = 0; i < things.Size(); ++i) {
        places.push_back(static_cast<int>(rng() % static_cast<uint32_t>(count)));
    }
    std::sort(places.begin(), places.end());   // in order: the trees along the map; shuffled: Arena's order
    for (int i = 0; i < things.Size(); ++i) {
        Thing* const t = things.At(i);
        t->resource = true;
        t->model = true;
        t->deciduous = i % 3 == 0;
        t->tree.x = static_cast<float>(places[static_cast<size_t>(i)] % size);
        t->tree.y = static_cast<float>(places[static_cast<size_t>(i)] / size);
        t->tree.crown[5] = 3.0f;
        cells[static_cast<size_t>(places[static_cast<size_t>(i)])].occupant = t;
    }
    CellBlocks<Entry> blocks;
    long long reads = 0;
    constexpr int kSlices = 16;
    const int per = count / kSlices;
    int slice[2] = { 0, kSlices / 2 };
    std::vector<Tree> want;
    TreeList got;
    bench::Compare(
        "tree_blocks: a slice of the leaves' scan", shape,
        [&](int side) {
            if (side == 0) {
                return;   // the old side keeps nothing: a write does not concern it
            }
            for (int i = 0; i < 3; ++i) {
                CellStamp::NoteWrite(AsMap(&cells[rng() % cells.size()]));
            }
        },
        [&] {
            want.clear();
            Walk(cells, slice[0] * per, (slice[0] + 1) * per, want);
            slice[0] = (slice[0] + 1) % kSlices;
            return bench::Keep(want.size());
        },
        [&] {
            got.Clear();
            blocks.ForEach(cells.data(), size, slice[1] * per, (slice[1] + 1) * per, In{ cells.data(), size, reads },
                           [&](const Entry& e) {
                               if (!e.thing->deciduous || e.thing->tree.crown[5] <= e.thing->tree.crown[2]) return;
                               got.Add(e.thing->tree);
                           });
            slice[1] = (slice[1] + 1) % kSlices;
            return bench::Keep(got.Size());
        });
    CellStamp::Invalidate();
}
