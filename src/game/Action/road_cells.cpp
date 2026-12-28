// src/game/Action/road_cells.cpp -- see road_cells.h.
#include "Action/road_cells.h"

namespace RoadCells {

void Index::Reset(int32_t mapSize, int32_t blockSize) {
    size   = mapSize;
    block  = blockSize;
    blocks = mapSize / blockSize;
    type.assign(static_cast<size_t>(size) * static_cast<size_t>(size), kNone);
    count.assign(static_cast<size_t>(blocks) * static_cast<size_t>(blocks), 0);
}

void Index::Set(int32_t cell, uint8_t roadType) {
    const uint8_t before = type[static_cast<size_t>(cell)];
    type[static_cast<size_t>(cell)] = roadType;
    const bool had = before != kNone;
    const bool has = roadType != kNone;
    if (had == has) return;
    const int32_t blockCol = cell % size / block;
    const int32_t blockRow = cell / size / block;
    uint16_t& roads = count[static_cast<size_t>(blockRow) * static_cast<size_t>(blocks) +
                            static_cast<size_t>(blockCol)];
    if (has) {
        ++roads;
    } else {
        --roads;
    }
}

}  // namespace RoadCells
