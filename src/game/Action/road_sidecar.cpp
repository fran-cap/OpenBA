// src/game/Action/road_sidecar.cpp -- see road_sidecar.h.
#include "Action/road_sidecar.h"

#include "Game/Map.h"
#include "Game/terrain_sidecar.h"   // TerrainSidecar::Generation
#include "stress_harness.h"         // g_verifyOn, StressHarness_Verify

#include <cstddef>

static_assert(RoadCells::kNone == MapCell::kNoRoadBatch);

namespace RoadSidecar {

namespace {

RoadCells::Index g_index;   // main thread only, as the road mesh
const MapCell*   g_base       = nullptr;
int32_t          g_count      = 0;
uint32_t         g_generation = 0;

void Build(const MapCell* cells, int32_t count, int32_t size, int32_t block) {
    g_index.Reset(size, block);
    for (int32_t i = 0; i < count; ++i) {
        const uint8_t type = cells[i].roadType;
        if (type != RoadCells::kNone) g_index.Set(i, type);
    }
    g_base       = cells;
    g_count      = count;
    g_generation = TerrainSidecar::Generation();
}

// COMPPROF=4: the kept index against a fresh one. Detail = the first wrong cell, or -1 - the
// first wrong block. The fresh one stays, so that one stale byte is counted once.
void Verify(const MapCell* cells, int32_t count, int32_t size, int32_t block) {
    const RoadCells::Index kept = g_index;
    Build(cells, count, size, block);
    long long detail = 0;
    bool ok = true;
    for (size_t i = 0; ok && i < kept.type.size(); ++i) {
        if (kept.type[i] != g_index.type[i]) {
            ok = false;
            detail = static_cast<long long>(i);
        }
    }
    for (size_t i = 0; ok && i < kept.count.size(); ++i) {
        if (kept.count[i] != g_index.count[i]) {
            ok = false;
            detail = -1 - static_cast<long long>(i);
        }
    }
    StressHarness_Verify("RoadSidecar", ok, detail);
}

}  // namespace

const RoadCells::Index* Get(const Map& map, int32_t block) {
    const MapCell* const cells = map.cells.GetData();
    const int32_t        count = map.cells.GetSize();
    const int32_t        size  = map.size;
    // A loaded array may be longer than size * size (Map::CellsCoverSize).
    if (!RoadCells::Index::Fits(size, block) || static_cast<int64_t>(size) * size != count) return nullptr;
    if (cells != g_base || count != g_count || block != g_index.block ||
        g_generation != TerrainSidecar::Generation()) {
        Build(cells, count, size, block);
    } else if (g_verifyOn) {
        Verify(cells, count, size, block);
    }
    return &g_index;
}

void NoteWrite(const MapCell* cell) {
    // A stale generation is rebuilt before the next read; its array may be freed or replaced.
    if (g_base == nullptr || g_generation != TerrainSidecar::Generation()) return;
    if (cell < g_base || cell >= g_base + g_count) return;
    g_index.Set(static_cast<int32_t>(cell - g_base), cell->roadType);
}

}  // namespace RoadSidecar
