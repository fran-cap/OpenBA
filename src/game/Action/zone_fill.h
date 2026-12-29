#pragma once
// ============================================================================
// src/game/Action/zone_fill.h -- the zone flood of Map::FillZones on dense arrays
// ============================================================================
// NOT RETAIL, the same labels by proof (docs/extensions/handins/ZONEFILL.md).
//
// Retail (Map::FillZones 0x14009c480, Map::FillZone 0x14009c170) floods over the cell
// array itself: 48-byte records of which it uses a zone word and a type byte, so one
// fill streams the whole array (12.6 MB on a 512 map) through the cache twice or more.
// Label gives every cell the same zone from one byte per cell in, one word per cell out.
//
// Pure: standard C++ and Game/PathType.h only (tests/unit/zone_fill_test.cpp).
// ============================================================================
#include <cstdint>
#include <vector>

namespace ZoneFill {

// `walk` and `zones` hold size * size entries, row by row; walk[i] != 0 = a cell retail's
// fill may zone. Zones are numbered from 1 in the order of each zone's first cell; a cell
// that is not walkable gets 0. `work` is scratch, kept by the caller for its memory.
void Label(const uint8_t* walk, int32_t size, uint16_t* zones, std::vector<int32_t>& work);

}  // namespace ZoneFill
