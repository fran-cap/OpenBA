// src/game/Action/zone_fill.cpp -- see zone_fill.h.
#include "Action/zone_fill.h"

#include <cstddef>
#include <cstring>

namespace ZoneFill {

namespace {

// Queues one cell of every unzoned walkable run that touches columns [first, last] of the
// row starting at `row`. Retail queues each such cell. A run is zoned whole when its first
// queued cell is taken, so its other cells would be dropped then.
void QueueRow(const uint8_t* walk, const uint16_t* zones, int32_t row, int32_t first, int32_t last,
              std::vector<int32_t>& work) {
    bool inRun = false;
    for (int32_t i = row + first; i <= row + last; ++i) {
        const bool open = walk[i] != 0 && zones[i] == 0;
        if (open && !inRun) work.push_back(i);
        inRun = open;
    }
}

// Retail's FillZone. It takes cells first in, first out; the order cannot matter, because
// the set reached does not depend on it, so this takes the last one and stays in cache.
void Flood(const uint8_t* walk, int32_t size, int32_t seed, uint16_t zone, uint16_t* zones,
           std::vector<int32_t>& work) {
    work.clear();
    work.push_back(seed);
    while (!work.empty()) {
        const int32_t cell = work.back();
        work.pop_back();
        if (zones[cell] != 0) continue;

        const int32_t y   = cell / size;
        const int32_t row = y * size;
        int32_t left  = cell - row;
        int32_t right = left;
        while (left > 0 && walk[row + left - 1] != 0) --left;
        while (right < size - 1 && walk[row + right + 1] != 0) ++right;
        for (int32_t x = left; x <= right; ++x) zones[row + x] = zone;

        // One column wider on each side, so a zone passes diagonally. Retail's bounds are
        // strict (0x14009c170: rowStart < left - 1, right + 1 < rowEnd): never into the
        // first or the last column. Kept, it decides which cells are connected.
        if (left - 1 > 0) --left;
        if (right + 1 < size - 1) ++right;
        if (y > 0) QueueRow(walk, zones, row - size, left, right, work);
        if (y < size - 1) QueueRow(walk, zones, row + size, left, right, work);
    }
}

}  // namespace

void Label(const uint8_t* walk, int32_t size, uint16_t* zones, std::vector<int32_t>& work) {
    const int32_t count = size * size;
    std::memset(zones, 0, static_cast<size_t>(count) * sizeof(zones[0]));
    uint16_t next = 1;   // retail's 16-bit counter
    for (int32_t i = 0; i < count; ++i) {
        if (walk[i] == 0 || zones[i] != 0) continue;
        Flood(walk, size, i, next, zones, work);
        ++next;
    }
}

}  // namespace ZoneFill
