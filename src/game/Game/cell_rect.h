#pragma once
// ============================================================================
// src/game/Game/cell_rect.h -- the two walks over a footprint's lastGrownDescription
// ============================================================================
// NOT RETAIL's order, the same result (docs/extensions/handins/CACHE_COMPS.md).
//
// Retail walks the rectangle column by column. On a 512 map one row is 24,576 bytes, so
// every cell of a column falls into the same L1 set and the lines two neighbouring
// columns share are fetched again. Here the walk is row by row.
//
//   StampIdentity  every cell of the rectangle ends up holding `identity` and nothing
//                  else is read or written, so the order cannot show. A cell that holds
//                  it already is not stored to: its line stays clean.
//   HasIdentity    answers whether ANY cell holds `identity`; it reads only.
//
// Both keep retail's unchecked cell index: a rectangle that leaves the map reaches the
// same cells it reaches in retail.
// ============================================================================
#include <cstdint>
#include "Game/Map.h"

namespace CellRect {

// `cells` is the map's cell array, `dim` its edge. Nothing happens when w <= 0 or h <= 0.
inline void StampIdentity(MapCell* cells, int32_t dim, int x, int y, int w, int h,
                          ComponentDescription* identity) {
    for (int64_t dy = 0; dy < h; ++dy) {
        const int64_t row = (dy + y) * dim + x;
        for (int64_t dx = 0; dx < w; ++dx) {
            MapCell& cell = cells[row + dx];
            if (cell.lastGrownDescription != identity) {
                cell.lastGrownDescription = identity;
            }
        }
    }
}

inline bool HasIdentity(const MapCell* cells, int32_t dim, int x, int y, int w, int h,
                        const ComponentDescription* identity) {
    for (int64_t dy = 0; dy < h; ++dy) {
        const int64_t row = (dy + y) * dim + x;
        for (int64_t dx = 0; dx < w; ++dx) {
            if (cells[row + dx].lastGrownDescription == identity) return true;
        }
    }
    return false;
}

}  // namespace CellRect
