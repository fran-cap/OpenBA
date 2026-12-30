// tests/bench/bench_road_cells.cpp -- CACHE_ROAD: finding the road cells of a mesh rebuild
#include "../unit/road_cells_test.cpp"

#include "bench.h"

BENCH(road_cells) {
    if (shape.shuffled) {
        return;   // a dense grid: no object order
    }
    const int size = shape.mapSize;
    constexpr int kBlock = 32;
    std::vector<Cell48> cells = NoRoads(size);
    RoadCells::Index roads;
    roads.Reset(size, kBlock);
    // Straight roads in the middle half of the map, about 1,500 cells per scale step.
    std::mt19937 rng(14);
    for (int road = 0; road < 50 * shape.scale; ++road) {
        const int x = size / 4 + static_cast<int>(rng() % (size / 2 - 32));
        const int y = size / 4 + static_cast<int>(rng() % (size / 2 - 32));
        const bool across = rng() % 2 == 0;
        for (int i = 0; i < 30; ++i) {
            const int cell = across ? y * size + x + i : (y + i) * size + x;
            cells[static_cast<size_t>(cell)].roadType = 1;
            roads.Set(cell, 1);
        }
    }
    const auto hash = [](const std::vector<Visit>& visits) {
        uint64_t h = visits.size();
        for (size_t i = 0; i < visits.size(); i += 64) {
            h = bench::Mix(h, static_cast<uint64_t>(visits[i].row * 4096 + visits[i].col));
        }
        return h;
    };
    bench::Compare(
        "road_cells: a rebuild's scan", shape, [&] { return hash(Retail(cells, size, kBlock)); },
        [&] { return hash(Dense(roads)); });
}
