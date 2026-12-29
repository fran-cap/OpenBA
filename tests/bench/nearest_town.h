#pragma once
// ============================================================================
// tests/bench/nearest_town.h -- the town that both versions of the nearest-character query walk
// ============================================================================
// bench_nearest.cpp has origin/main's query, bench_nearest_gridpos.cpp the one of
// perf/misscensus-charactergrid. A candidate's position is where the game has it: slot -> character ->
// model -> translation. The branch's own copy of the positions, by slot index, is `placed`.
// ============================================================================
#include "bench.h"
#include "math/Math.h"

namespace nearest {

struct Model {
    uint8_t       head[0x40];
    Math::Vector3 pos;
};
struct Character {
    uint8_t head[0x80];
    Model*  model;
};
struct Slot {   // CharacterGridSlot's 24 bytes
    Character* character;
    int32_t    prev;
    int32_t    next;
    int32_t    cell;
    int32_t    pad;
};
struct Placed {   // CharacterGrid::PlacedPos
    const Character* who;
    float            x, y, z;
    float            radius;
};

constexpr float kWorldSize = 2048.0f;
constexpr int   kLevels    = 8;

struct Town {
    bench::Arena<Character> characters;
    bench::Arena<Model>     models;
    std::vector<Slot>       slots;
    std::vector<Placed>     placed;
    std::vector<int32_t>    cellHead;
    std::vector<int32_t>    cellOccupancy;
    std::vector<int>        askers;

    explicit Town(const bench::Shape& shape);
};

// One query per asker: the nearest other character within half a tile, as the walkers ask it.
using QueryFn = uint64_t (*)(const Town& town);
uint64_t QueryMain(const Town& town);      // bench_nearest.cpp
uint64_t QueryGridPos(const Town& town);   // bench_nearest_gridpos.cpp

}  // namespace nearest
