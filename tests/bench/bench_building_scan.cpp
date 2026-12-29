// tests/bench/bench_building_scan.cpp -- CACHE_EXTSCAN C16: ext.winter_ice's buildings in water
#include "../unit/ext_building_scan_test.cpp"

#include "bench.h"

// A town of buildings and trees on a map with a river; three cells are written before each call.
BENCH(building_scan) {
    CellStamp::Invalidate();
    std::mt19937 rng(16);
    bench::Arena<Building> things(shape.entities, 0x90, shape.shuffled, 13);
    World w;
    w.size = shape.mapSize;
    const size_t count = static_cast<size_t>(w.size) * static_cast<size_t>(w.size);
    w.cells.resize(count);
    w.ground.assign(count, 1);
    for (size_t i = 0; i < count; ++i) {
        w.cells[i].water = i % static_cast<size_t>(w.size) < 12;
    }
    for (int i = 0; i < things.Size(); ++i) {
        const bool building = i < shape.buildings;
        things.At(i)->post = i < 4;
        const int side = building ? 4 : 1;
        const int x = static_cast<int>(rng() % static_cast<uint32_t>(w.size - side));
        const int y = static_cast<int>(rng() % static_cast<uint32_t>(w.size - side));
        for (int k = 0; k < side * side; ++k) {
            w.cells[static_cast<size_t>((y + k / side) * w.size + x + k % side)].occupant = things.At(i);
        }
    }
    Scan scan;
    long long reads = 0;
    std::vector<int> blocked;
    std::vector<Building*> posts;
    const auto hash = [](const std::vector<int>& cells, const std::vector<Building*>& found) {
        return bench::Mix(cells.size(), found.size());
    };
    bench::Compare(
        "building_scan: the ice's buildings", shape,
        [&](int side) {
            if (side == 0) {
                return;   // the old side keeps nothing: a write does not concern it
            }
            for (int i = 0; i < 3; ++i) {
                CellStamp::NoteWrite(AsMap(&w.cells[rng() % count]));
            }
        },
        [&] {
            blocked.clear();
            posts.clear();
            Walk(w, blocked, posts);
            return hash(blocked, posts);
        },
        [&] {
            scan.Update(KeyOf(w), w.groundClock, In{ w, reads });
            return hash(scan.Blocked(), scan.Posts());
        });
    CellStamp::Invalidate();
}
