// ============================================================================
// src/game/Game/worldgen_cells.h -- the per-cell loops of e5d0 and cf440 (block WGPAR)
// ============================================================================
// The cell loops of the base heightmap (e5d0, 0x1400ce5d0) and the blend / splat
// texture (cf440, 0x1400cf440), moved out of worldgen.cpp unchanged except that each
// runs its rows through System::ParallelFor (system/parallel_for.h). The callers in
// worldgen.cpp keep every RNG draw, every allocation and the Perlin construction, in
// retail's order; these functions draw nothing. Each says why its split is exact.
// A separate TU so the unit tests (tests/unit/wg_parallel_test.cpp) link the real
// loops against a sequential reference. docs/extensions/handins/WGPAR.md
// ============================================================================
#pragma once

#include <cstdint>

namespace RtUtility { struct PerlinNoise; }

// e5d0's loop: fills the (dim+1)^2 float heightmap from the two noise fields.
void WgCells_BaseHeightmap(float* heightmap, int dim,
                           const RtUtility::PerlinNoise* pn1, const RtUtility::PerlinNoise* pn2);

// cf440's three passes over the dim x dim texels. `scratch` holds dim*dim records of
// 6 floats {x, y, h, nx, ny, nz}; `out` dim*dim RGBA bytes. Call in this order.
void WgCells_BlendScratch(const float* hm, int dim, float* scratch);
void WgCells_BlendRockGrass(const float* scratch, int dim, const RtUtility::PerlinNoise* pn, uint8_t* out);
void WgCells_BlendOcclusion(const float* scratch, int dim, uint8_t* out);

// [PERLINPRE] The scatter noise of StartTown_SpawnResources (a12b0's per-pool cell loop,
// starttown.cpp), precomputed: out[y * dim + x] = Generate(pn, (float)x * scale,
// (float)y * scale) for the dim x dim cells, rows split. The caller keeps the RandTol
// draws, the Perlin ctor and the whole serial loop; this draws nothing.
// docs/extensions/handins/PERLINPRE.md
void WgCells_PerlinTable(float* out, int dim, const RtUtility::PerlinNoise* pn, float scale);

// The scatter's height and slope test (a12b0, 0x1400a1931..0x1400a1952): three COMISS + JA, so a
// cell is refused only when minHeight > h, h > maxHeight or maxAngle > normalZ. Both ends of the
// height range are INCLUSIVE: a template whose range ends at 0 with maxAngle 1 (a mod's bog) takes
// exactly the flat cells at height 0, and one with minHeight == maxHeight takes that one height.
inline bool WgCells_ScatterHeightSlopeOk(float h, float normalZ, float minHeight, float maxHeight,
                                         float maxAngle) {
    if (minHeight > h) {
        return false;
    }
    if (h > maxHeight) {
        return false;
    }
    if (maxAngle > normalZ) {
        return false;
    }
    return true;
}
