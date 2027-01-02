// ============================================================================
// tests/unit/place_cell_test.cpp -- PLACECELL: an equal (ux, uy, level) means an equal cell
// ============================================================================
// src/game/Component/place_cell.h keeps, per character index, the cell coordinates a slot's
// cell was computed from, and CharacterGrid::Place (charmanager.cpp) skips the Morton step
// while they are unchanged. These tests walk characters over two grids through a literal copy
// of Place's arithmetic (the float pair, the clamps, the Morton interleave, the level base) and
// check every skip against the full computation, with index reuse, a grid change and positions
// outside the grid in the script.
// ============================================================================
#include "unit.h"
#include "Component/place_cell.h"

#include <cstdint>
#include <vector>

namespace {

struct Lcg {
    uint64_t s;
    uint32_t Next() {
        s = s * 6364136223846793005ULL + 1442695040888963407ULL;
        return static_cast<uint32_t>(s >> 33);
    }
    float Range(float lo, float hi) {
        return lo + (hi - lo) * (static_cast<float>(Next() & 0xffffff) / 16777216.0f);
    }
};

struct Pair {
    uint32_t ux;
    uint32_t uy;
};

// Place's pair: center offset, scale, truncate, clamp.
Pair PairOf(float x, float y, float world, int level) {
    const int cellsPerSide = 1 << level;
    const float cellsPerUnit = 1.0f / (world / static_cast<float>(cellsPerSide));
    float cx = x + world * 0.5f;
    float cy = y + world * 0.5f;
    cx *= cellsPerUnit;
    cy *= cellsPerUnit;
    uint32_t ux = static_cast<uint32_t>(static_cast<int>(cx));
    uint32_t uy = static_cast<uint32_t>(static_cast<int>(cy));
    if (static_cast<int>(ux) < 0) ux = 0;
    if (static_cast<int>(uy) < 0) uy = 0;
    if (cellsPerSide <= static_cast<int>(ux)) ux = cellsPerSide - 1;
    if (cellsPerSide <= static_cast<int>(uy)) uy = cellsPerSide - 1;
    return Pair{ ux, uy };
}

// Place's Morton interleave and level base.
int CellOf(uint32_t ux, uint32_t uy, int level) {
    ux = (ux << 8 | ux) & 0xff00ff;
    ux = (ux << 4 | ux) & 0xf0f0f0f;
    ux = ux * 4 | ux;
    uy = (uy << 8 | uy) & 0xff00ff;
    uy = (uy << 4 | uy) & 0xf0f0f0f;
    uy = (uy * 4 | uy) & 0x33333333;
    const uint32_t A = (uy * 2 | uy) * 2;
    const uint32_t B = ux & 0x33333333;
    const uint32_t E = (ux & 0x22222222) * 2;
    const uint32_t morton = ((((A ^ B) & 0x55555555) ^ A) | E);
    return static_cast<int>(morton) + ((1 << (2 * level)) - 1) / 3;
}

}  // namespace

// Every pair of retail's leaf level, and the pairs of the other levels: one key per cell.
UNIT_TEST(place_cell_key_is_one_to_one) {
    for (int level = 0; level <= 7; ++level) {
        const uint32_t side = 1u << level;
        std::vector<uint32_t> keyOf((size_t{1} << (2 * level)), PlaceCell::kNoKey);
        const int base = ((1 << (2 * level)) - 1) / 3;
        for (uint32_t uy = 0; uy < side; ++uy) {
            for (uint32_t ux = 0; ux < side; ++ux) {
                const uint32_t key = PlaceCell::Key(ux, uy, level);
                CHECK(key != PlaceCell::kNoKey);
                CHECK_EQ(key & 0xfffu, ux);
                CHECK_EQ((key >> 12) & 0xfffu, uy);
                CHECK_EQ(static_cast<int>((key >> 24) & 0x7fu), level);
                uint32_t& seen = keyOf[static_cast<size_t>(CellOf(ux, uy, level) - base)];
                CHECK_EQ(seen, PlaceCell::kNoKey);   // the cells are distinct as the keys are
                seen = key;
            }
        }
    }
    CHECK_EQ(PlaceCell::Key(1, 1, -1), PlaceCell::kNoKey);
    CHECK_EQ(PlaceCell::Key(1, 1, PlaceCell::kMaxLevel + 1), PlaceCell::kNoKey);
}

UNIT_TEST(place_cell_equal_pair_is_equal_cell) {
    struct Walker {
        float x, y;
        int level;
        int cell;   // the slot's, -1 = none
    };
    const int kWalkers = 300;
    const float kWorld = 2048.0f;
    Lcg rng{ 20270102 };
    PlaceCell::Keys keys;
    int gridA = 0, gridB = 0;
    const void* grid = &gridA;
    std::vector<Walker> walkers(kWalkers);
    for (Walker& w : walkers)
        w = Walker{ rng.Range(-1100.0f, 1100.0f), rng.Range(-1100.0f, 1100.0f), 7, -1 };
    long long skips = 0, moves = 0;
    for (int tick = 0; tick < 2000; ++tick) {
        if (tick == 1000) {   // another grid: nothing of the first one's may answer
            keys.ForgetGrid(grid);
            grid = &gridB;
            for (Walker& w : walkers) w.cell = -1;
        }
        for (int i = 0; i < kWalkers; ++i) {
            Walker& w = walkers[static_cast<size_t>(i)];
            if (rng.Next() % 5000 == 0) {   // Release, then Register of another character
                keys.Forget(i);
                w = Walker{ rng.Range(-1100.0f, 1100.0f), rng.Range(-1100.0f, 1100.0f),
                            static_cast<int>(rng.Next() % 8), -1 };
            }
            w.x += rng.Range(-0.5f, 0.6f);
            w.y += rng.Range(-0.5f, 0.6f);
            const Pair p = PairOf(w.x, w.y, kWorld, w.level);
            const uint32_t key = PlaceCell::Key(p.ux, p.uy, w.level);
            const int cell = CellOf(p.ux, p.uy, w.level);
            if (w.cell >= 0 && keys.Same(grid, i, key)) {
                CHECK_EQ(w.cell, cell);
                ++skips;
                continue;
            }
            if (w.cell != cell) ++moves;
            w.cell = cell;
            keys.Put(grid, i, key);
        }
    }
    CHECK(skips > 500000);
    CHECK(moves > kWalkers);
}

UNIT_TEST(place_cell_keys_forget) {
    PlaceCell::Keys keys;
    int a = 0, b = 0;
    const uint32_t key = PlaceCell::Key(3, 4, 7);
    CHECK(!keys.Same(&a, 5, key));
    keys.Put(&a, 5, key);
    CHECK(keys.Same(&a, 5, key));
    CHECK(!keys.Same(&b, 5, key));
    CHECK(!keys.Same(&a, 6, key));
    CHECK(!keys.Same(&a, 5, PlaceCell::Key(3, 4, 6)));
    keys.Put(&b, 9, key);   // the other grid takes the table over
    CHECK(!keys.Same(&a, 5, key));
    CHECK(!keys.Same(&b, 5, key));
    CHECK(keys.Same(&b, 9, key));
    keys.ForgetGrid(&a);
    CHECK(keys.Same(&b, 9, key));
    keys.Forget(9);
    CHECK(!keys.Same(&b, 9, key));
    keys.Put(&b, 9, PlaceCell::kNoKey);   // a level past the key's range never matches
    CHECK(!keys.Same(&b, 9, PlaceCell::kNoKey));
    keys.Forget(100000);
}
