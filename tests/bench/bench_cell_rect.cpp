// tests/bench/bench_cell_rect.cpp -- CACHE_COMPS C23, C24: footprints down the columns against along the rows
#include "../unit/cell_rect_test.cpp"

#include "bench.h"

BENCH(cell_rect) {
    if (shape.shuffled) {
        return;   // a dense grid: no object order
    }
    const int dim = shape.mapSize;
    std::unique_ptr<MapCell[]> cells(new MapCell[static_cast<size_t>(dim) * static_cast<size_t>(dim)]());
    std::mt19937 rng(23);
    struct Place {
        int x;
        int y;
    };
    std::vector<Place> pastures;
    std::vector<Place> fields;
    for (int i = 0; i < 40 * shape.scale; ++i) {
        pastures.push_back({ static_cast<int>(rng() % (dim - 20)), static_cast<int>(rng() % (dim - 20)) });
    }
    for (int i = 0; i < 200 * shape.scale; ++i) {
        fields.push_back({ static_cast<int>(rng() % (dim - 15)), static_cast<int>(rng() % (dim - 15)) });
    }
    // The value is already there, as in a standing pasture.
    bench::Compare(
        "cell_rect: 40 pastures stamped", shape,
        [&] {
            for (const Place& p : pastures) {
                RetailStamp(cells.get(), dim, p.x, p.y, 20, 20, Id(3));
            }
            return uint64_t{ 0 };
        },
        [&] {
            for (const Place& p : pastures) {
                CellRect::StampIdentity(cells.get(), dim, p.x, p.y, 20, 20, Id(3));
            }
            return uint64_t{ 0 };
        });
    bench::Compare(
        "cell_rect: 200 fields asked, no match", shape,
        [&] {
            uint64_t hits = 0;
            for (const Place& p : fields) {
                hits += RetailHas(cells.get(), dim, p.x, p.y, 15, 15, Id(5));
            }
            return hits;
        },
        [&] {
            uint64_t hits = 0;
            for (const Place& p : fields) {
                hits += CellRect::HasIdentity(cells.get(), dim, p.x, p.y, 15, 15, Id(5));
            }
            return hits;
        });
}
