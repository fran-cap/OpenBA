// ============================================================================
// tests/unit/cell_rect_test.cpp -- src/game/Game/cell_rect.h against retail's order
// ============================================================================
// Map::StampCellRefs (0x14009f770) and Map::HasIdentityInRect (0x14009fb60) transcribed
// column by column, and the row-order versions, on every rectangle of a small map and on
// random ones (docs/extensions/handins/CACHE_COMPS.md).
// ============================================================================
#include "unit.h"
#include "Game/cell_rect.h"

#include <cstring>
#include <memory>
#include <random>

namespace {

ComponentDescription* Id(int n) {
    return reinterpret_cast<ComponentDescription*>(static_cast<uintptr_t>(n) * 16);   // CAST-OK: a tag, never read
}

void RetailStamp(MapCell* cells, int dim, int x, int y, int w, int h, ComponentDescription* ref) {
    if (w <= 0) return;
    for (int64_t dx = 0; dx < w; ++dx) {
        for (int64_t dy = 0; dy < h; ++dy) {
            cells[(dy + y) * dim + x + dx].lastGrownDescription = ref;
        }
    }
}

bool RetailHas(const MapCell* cells, int width, int x, int y, int w, int h, const ComponentDescription* want) {
    for (int64_t dx = 0; dx < w; ++dx) {
        const MapCell* cell = &cells[((int64_t)width * y) + dx + x];
        for (int64_t dy = 0; dy < h; ++dy) {
            if (cell->lastGrownDescription == want) return true;
            cell += width;
        }
    }
    return false;
}

// Both maps start equal; after both stamps every byte must be equal.
struct Pair {
    int dim;
    std::unique_ptr<MapCell[]> retail;
    std::unique_ptr<MapCell[]> fast;

    explicit Pair(int d) : dim(d), retail(new MapCell[Count()]()), fast(new MapCell[Count()]()) {}
    size_t Count() const { return static_cast<size_t>(dim) * dim; }
    bool Same() const {
        for (size_t i = 0; i < Count(); ++i) {
            if (retail[i].lastGrownDescription != fast[i].lastGrownDescription) return false;
        }
        return true;
    }
};

void Fill(Pair& pair, std::mt19937& rng, int kinds) {
    for (size_t i = 0; i < pair.Count(); ++i) {
        ComponentDescription* id = Id(static_cast<int>(rng() % kinds));
        pair.retail[i].lastGrownDescription = id;
        pair.fast[i].lastGrownDescription = id;
    }
}

}  // namespace

UNIT_TEST(cell_rect_every_rectangle_of_a_small_map) {
    constexpr int kDim = 6;
    std::mt19937 rng(11);
    int differences = 0;
    for (int y = 0; y < kDim; ++y) {
        for (int x = 0; x < kDim; ++x) {
            for (int h = -1; h <= kDim - y; ++h) {
                for (int w = -1; w <= kDim - x; ++w) {
                    Pair pair(kDim);
                    Fill(pair, rng, 9);
                    for (int id = 0; id < 10; ++id) {
                        const bool want = RetailHas(pair.retail.get(), kDim, x, y, w, h, Id(id));
                        differences += CellRect::HasIdentity(pair.fast.get(), kDim, x, y, w, h, Id(id)) != want;
                    }
                    RetailStamp(pair.retail.get(), kDim, x, y, w, h, Id(3));
                    CellRect::StampIdentity(pair.fast.get(), kDim, x, y, w, h, Id(3));
                    differences += !pair.Same();
                }
            }
        }
    }
    CHECK_EQ(differences, 0);
}

UNIT_TEST(cell_rect_random_stamps_and_queries) {
    std::mt19937 rng(12);
    int differences = 0;
    int hits = 0;
    constexpr int kDim = 64;
    Pair pair(kDim);
    Fill(pair, rng, 40);
    for (int step = 0; step < 4000; ++step) {
        const int w = 1 + static_cast<int>(rng() % 20);
        const int h = 1 + static_cast<int>(rng() % 20);
        // An x past the edge wraps into the next row, as retail's unchecked index does.
        const int x = static_cast<int>(rng() % kDim);
        const int y = static_cast<int>(rng() % (kDim - h));
        ComponentDescription* id = Id(static_cast<int>(rng() % 40));
        const bool want = RetailHas(pair.retail.get(), kDim, x, y, w, h, id);
        hits += want;
        differences += CellRect::HasIdentity(pair.fast.get(), kDim, x, y, w, h, id) != want;
        if (step % 3 == 0) {
            RetailStamp(pair.retail.get(), kDim, x, y, w, h, id);
            CellRect::StampIdentity(pair.fast.get(), kDim, x, y, w, h, id);
        }
    }
    CHECK(pair.Same());
    CHECK_EQ(differences, 0);
    CHECK(hits > 100 && hits < 3900);
}
