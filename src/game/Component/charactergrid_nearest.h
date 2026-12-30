#pragma once
// ============================================================================
// src/game/Component/charactergrid_nearest.h -- BESTTARGET (perf, byte-identical)
//
// The walk of CharacterGrid::QueryNearestCharacter 0x140092260 (retail body:
// CharacterGrid::QueryNearestCharacterRetail, action_pf_roots_misc.cpp), with the same
// result, the same visit order and the same float expressions, at a lower cost:
//
//  * No CharacterGridWalker. Retail's walker::Init 0x140018dd0 zeroes all 256 nodes
//    (6 KB of stores on a stack local) before pushing the root; every node the query ever
//    reads was written by a push first, so those stores are dead. Here a small stack of
//    nodes is used and only pushes write it.
//  * Children are tested when they are made, not when they are popped. Retail's
//    Subdivide 0x140018880 pushes all four children (cell 4i+1..4i+4) and the query pops
//    and drops the ones whose subtree is empty (cellOccupancy <= 0) or whose loose box
//    misses the query box. The drop has no side effect and nothing the test reads changes
//    during a query (the query writes only *best and locals), so testing at push time
//    keeps exactly the nodes retail processes, in the same LIFO order (4, 3, 2, 1 among
//    the survivors).
//  * The candidates of a cell are scored from the slot array and the position the policy
//    gives for a slot (GRIDPOS: the grid's own copy of the model translation, the same
//    bits), so no candidate's character or model is read unless there is a type filter.
//    The scoring is retail's, in retail's order: skip *exclude, the optional exact-type
//    filter, dsq = Vector3::Dot(diff, diff), keep it on a strict `dsq < best` (the first
//    of equal distances wins).
//
// The policy P supplies the character type and three reads:
//   P::Char                                  the character type
//   static Char* Get(const Slot&)            the slot's character
//   static const float* Pos(Char*, int slot) the x, y, z of the character's model translation
//   static bool Keep(Char*, int typeId)      the type filter (typeId != 0 only)
// Slot is any record with int32 `prev` (CharacterGridSlot; the unit test's own record).
//
// Returns false (and writes nothing) only when `levels` is deeper than the node stack can
// hold; the caller then runs the retail body. The game grid has levels == 8 (22 nodes at
// most on the stack).
// ============================================================================
#include <cmath>
#include <cstdint>
#include <cstring>
#include "math/Math.h"   // Math::Vector3 / Scalar / Dot: the retail dsq expression
#include "Component/charactergrid_near_index.h"   // NEARINDEX: PlacedEntry, NearIndex

namespace CharGridNearest {

struct Node {
    float cx, cy, cz;   // walker node center[0..2]
    float ex, ey, ez;   // walker node extent[0..2]
    int32_t cell;
    int32_t depth;
};

// Node stack capacity. A pop pushes at most four, so the stack holds at most
// 1 + 3 * (levels - 1) nodes.
constexpr int kStack = 96;
constexpr int kMaxLevels = (kStack - 1) / 3;   // 31

// 0x140092260's node box against the query box, every float operation as retail writes
// it: ext = (2.0 * e0, 2.0 * e1, g_fUVScale * e2); min = padLo + (center - ext),
// max = padHi + (ext + center), padLo = (0, 0, -1), padHi = (0, 0, 1) (walker::Init's
// lo / hi); then Volume::Box::Intersect (InlBoxIsect).
inline bool NodeHits(const float* q, const Node& n) {
    const float f2 = 2.0f;
    const float fUV = 1.0f;
    const float extx = f2 * n.ex;
    const float exty = f2 * n.ey;
    const float extz = fUV * n.ez;
    const float minx = 0.0f + (n.cx - extx);
    const float miny = 0.0f + (n.cy - exty);
    const float minz = -1.0f + (n.cz - extz);
    const float maxx = 0.0f + (extx + n.cx);
    const float maxy = 0.0f + (exty + n.cy);
    const float maxz = 1.0f + (extz + n.cz);
    return q[0] <= maxx && minx <= q[3] && q[1] <= maxy && miny <= q[4] && q[2] <= maxz && minz <= q[5];
}

// Subdivide 0x140018880's child k (1..4) of `p`, its float operations in its order:
// h = e * 0.5, n = h * -1; child 1 = (cx + nx, cy + ny, cz + ez), 2 = (hx + cx, ny + cy,
// ez + cz), 3 = (nx + cx, hy + cy, ez + cz), 4 = (hx * 1 + cx, hy * 1 + cy, ez * 1 + cz);
// extent (hx, hy, ez), cell 4i + k, depth + 1.
inline void MakeChildren(const Node& p, Node* out) {
    const float hy = p.ey * 0.5f;
    const float hx = p.ex * 0.5f;
    const float ny = hy * -1.0f;
    const float nx = hx * -1.0f;
    const float one = 1.0f;
    const int d = p.depth + 1;
    out[0] = Node{p.cx + nx, p.cy + ny, p.cz + p.ez, hx, hy, p.ez, p.cell * 4 + 1, d};
    out[1] = Node{hx + p.cx, ny + p.cy, p.ez + p.cz, hx, hy, p.ez, p.cell * 4 + 2, d};
    out[2] = Node{nx + p.cx, hy + p.cy, p.ez + p.cz, hx, hy, p.ez, p.cell * 4 + 3, d};
    out[3] = Node{hx * one + p.cx, hy * one + p.cy, p.ez * one + p.cz, hx, hy, p.ez, p.cell * 4 + 4, d};
}

// One cell's list from `head` (>= 0), retail's order and scoring: the slots walked through
// `prev`, each scored in turn (skip *exclude, the type filter, dsq = Dot(diff, diff), keep on a
// strict `dsq < *fr2`). Query and QueryLeaves both score through this one body.
template <class P, class Slot>
inline void ScoreCell(int head, const Slot* slots, const float* point, int typeId,
                      typename P::Char* const* exclude, typename P::Char** best, float* fr2) {
    using Char = typename P::Char;
    int ent = head;
    do {
        const int slot = ent;
        Char* c = P::Get(slots[slot]);
        ent = slots[slot].prev;
        if (c == *exclude) continue;
        if (typeId != 0 && !P::Keep(c, typeId)) continue;
        const float* pos = P::Pos(c, slot);
        Math::Vector3 diff(pos[0] - point[0], pos[1] - point[1], pos[2] - point[2]);
        const float dsq = diff.Dot(diff).v;
        if (dsq < *fr2) {
            *best = c;
            *fr2 = dsq;
        }
    } while (ent != head);
}

template <class P, class Slot>
bool Query(typename P::Char** best, const float* point, float radius, int typeId,
           typename P::Char* const* exclude, const Slot* slots, const int32_t* cellHead,
           const int32_t* cellOccupancy, float worldSize, int levels) {
    if (levels > kMaxLevels) return false;

    *best = nullptr;
    float fr2 = radius * radius;
    // the query box: min = point - radius, max = radius + point (retail's operand order)
    float q[6];
    q[0] = point[0] - radius; q[1] = point[1] - radius; q[2] = point[2] - radius;
    q[3] = radius + point[0]; q[4] = radius + point[1]; q[5] = radius + point[2];

    Node stack[kStack];
    int top = -1;
    {
        // walker::Init's root: center splat(0), extent (worldSize * 0.5, same, 0), cell 0
        const float half = worldSize * 0.5f;
        const Node root{0.0f, 0.0f, 0.0f, half, half, 0.0f, 0, 0};
        if (0 < cellOccupancy[0] && NodeHits(q, root)) stack[++top] = root;
    }

    while (top >= 0) {
        const Node n = stack[top--];

        const int head = cellHead[n.cell];
        if (-1 < head) ScoreCell<P, Slot>(head, slots, point, typeId, exclude, best, &fr2);

        if (n.depth + 1 < levels) {
            Node kids[4];
            MakeChildren(n, kids);
            for (int k = 0; k < 4; ++k) {
                if (0 < cellOccupancy[kids[k].cell] && NodeHits(q, kids[k])) stack[++top] = kids[k];
            }
        }
    }
    return true;
}

// ----------------------------------------------------------------------------
// LEAFWALK (perf, byte-identical): Query's answer without its node walk, for a grid whose
// linked characters all sit in leaf cells (depth levels - 1) and whose occupancy counts are
// the ones Link / Unlink keep (occupancy[c] = the characters linked in c's subtree). The
// caller checks the first (CharacterGrid::AllLinkedAtLeaves); the second holds by
// construction (Link / Unlink are the only writers of cellHead and cellOccupancy).
//
// Why it is the same answer:
//  * Retail visits a leaf when it and every ancestor have occupancy > 0 and every one of
//    their loose boxes hits the query box. A leaf with a list has occupancy >= 1, so do its
//    ancestors; a leaf without one adds nothing. An ancestor's loose box holds its child's
//    (child center = parent center +/- e/2, child half-width = e, parent half-width = 2e: a
//    margin of e/2, never less than 4 units against a float ulp of 2^-12 at 2048), so the
//    leaf's own box test decides. The z bound is the same (-1, +1) for every node: the root's
//    test is its test. Internal nodes hold no list (the precondition), so they add nothing.
//  * Order: Query pushes children 4i+1..4i+4 and pops them 4..1, a pre-order walk with the
//    children in descending index, so the leaves come in descending cell index. Here the hit
//    leaves are sorted the same way and each list is scored by ScoreCell, Query's own body.
//  * Floats: for worldSize = 2^k (LeafWalkExact) every Subdivide center is an odd multiple of
//    the leaf extent e = worldSize / 2^levels with at most 15 significant bits, so the leaf
//    center (2 ix + 1 - 2^D) * e, ext = 2 * e and both bounds are exact: the same bits as the
//    chain of halvings and adds Query computes. The compares are NodeHits' per axis.
// Returns false (and writes nothing) when the grid is not of that shape or a hit range is
// wider than kLeafAxis cells (a radius above a cell); the caller then runs Query.
// ----------------------------------------------------------------------------
constexpr int kLeafMaxLevels = 15;   // 4^14 leaves: every cell index fits an int32
constexpr int kLeafAxis = 3;         // a 0.5 probe hits 2 or 3 leaves of 16 per axis

inline bool LeafWalkExact(float worldSize, int levels) {
    if (levels < 1 || levels > kLeafMaxLevels) return false;
    uint32_t b;
    std::memcpy(&b, &worldSize, sizeof b);
    if ((b & 0x807fffffu) != 0) return false;   // negative, or not a power of two
    const int exp = static_cast<int>((b >> 23) & 0xffu);
    if (exp == 0 || exp == 0xff) return false;
    return exp - levels >= 1;   // the leaf extent is a normal float
}

// NodeHits' compares on one axis for a node at center c, extent e.
inline bool AxisHits(float qlo, float qhi, float c, float e) {
    const float ext = 2.0f * e;
    const float lo = 0.0f + (c - ext);
    const float hi = 0.0f + (ext + c);
    return qlo <= hi && lo <= qhi;
}

// The leaves 0..n-1 on one axis whose box hits [qlo, qhi], ascending, into out[kLeafAxis].
// False when more than kLeafAxis hit, or when a leaf at the edge of the scanned window hits
// (the window is the exact range widened by one each side, so that never happens; the test
// keeps the answer independent of the estimate's arithmetic).
inline bool AxisRange(float qlo, float qhi, float e, int n, int* out, int* count) {
    double dlo = std::ceil((static_cast<double>(qlo) / e + (n - 3)) * 0.5) - 1.0;
    double dhi = std::floor((static_cast<double>(qhi) / e + (n + 1)) * 0.5) + 1.0;
    if (dlo < 0.0) dlo = 0.0;
    if (dlo > n) dlo = n;
    if (dhi > n - 1) dhi = n - 1;
    if (dhi < -1.0) dhi = -1.0;
    *count = 0;
    if (!(dlo <= dhi)) return true;
    const int lo = static_cast<int>(dlo);
    const int hi = static_cast<int>(dhi);
    for (int i = lo; i <= hi; ++i) {
        const float c = static_cast<float>(2 * i + 1 - n) * e;
        if (!AxisHits(qlo, qhi, c, e)) continue;
        if ((i == lo && lo > 0) || (i == hi && hi < n - 1)) return false;
        if (*count == kLeafAxis) return false;
        out[(*count)++] = i;
    }
    return true;
}

// The Morton index of leaf (ix, iy): x in the even bits (child k - 1 = xbit + 2 * ybit).
inline uint32_t LeafMorton(uint32_t ix, uint32_t iy) {
    auto spread = [](uint32_t v) {
        v &= 0xffffu;
        v = (v | (v << 8)) & 0x00ff00ffu;
        v = (v | (v << 4)) & 0x0f0f0f0fu;
        v = (v | (v << 2)) & 0x33333333u;
        v = (v | (v << 1)) & 0x55555555u;
        return v;
    };
    return spread(ix) | (spread(iy) << 1);
}

template <class P, class Slot>
bool QueryLeaves(typename P::Char** best, const float* point, float radius, int typeId,
                 typename P::Char* const* exclude, const Slot* slots, const int32_t* cellHead,
                 const int32_t* cellOccupancy, float worldSize, int levels) {
    if (!LeafWalkExact(worldSize, levels)) return false;

    float fr2 = radius * radius;
    float q[6];
    q[0] = point[0] - radius; q[1] = point[1] - radius; q[2] = point[2] - radius;
    q[3] = radius + point[0]; q[4] = radius + point[1]; q[5] = radius + point[2];

    const float half = worldSize * 0.5f;
    const Node root{0.0f, 0.0f, 0.0f, half, half, 0.0f, 0, 0};
    if (!(0 < cellOccupancy[0] && NodeHits(q, root))) {
        *best = nullptr;
        return true;
    }

    const int depth = levels - 1;
    const int n = 1 << depth;
    float e = half;
    for (int d = 0; d < depth; ++d) e = e * 0.5f;   // Subdivide's halvings (exact)

    int xs[kLeafAxis];
    int ys[kLeafAxis];
    int nx = 0;
    int ny = 0;
    if (!AxisRange(q[0], q[3], e, n, xs, &nx)) return false;
    if (!AxisRange(q[1], q[4], e, n, ys, &ny)) return false;

    *best = nullptr;
    const int32_t base = static_cast<int32_t>(((int64_t{1} << (2 * depth)) - 1) / 3);
    int32_t cells[kLeafAxis * kLeafAxis];
    int nc = 0;
    for (int j = 0; j < ny; ++j) {
        for (int i = 0; i < nx; ++i) {
            const int32_t cell = base + static_cast<int32_t>(LeafMorton(static_cast<uint32_t>(xs[i]),
                                                                        static_cast<uint32_t>(ys[j])));
            int k = nc++;
            while (k > 0 && cells[k - 1] < cell) {   // descending: Query's visit order
                cells[k] = cells[k - 1];
                --k;
            }
            cells[k] = cell;
        }
    }
    int32_t heads[kLeafAxis * kLeafAxis];
    for (int k = 0; k < nc; ++k) heads[k] = cellHead[cells[k]];
    for (int k = 0; k < nc; ++k) {
        if (-1 < heads[k]) ScoreCell<P, Slot>(heads[k], slots, point, typeId, exclude, best, &fr2);
    }
    return true;
}

// ----------------------------------------------------------------------------
// NEARINDEX (perf, exact): Query's answer from the characters near the point, for a probe with
// no type filter. `entries` / `index` hold every linked character, bucketed by the position the
// query scores (charactergrid_near_index.h; kept by CharacterGrid, charmanager.cpp).
//
// Why it is the same answer:
//  * No candidate is missed. Query keeps a character only if dsq < r * r (as floats). Rounding
//    never reverses an order, so |x - px| >= r would give dsq >= r * r (the other two squares
//    are not negative); hence px - r < x < px + r, and x, a float, is in [fl(px - r), fl(px + r)].
//    NearIndex::Cell never decreases, so x's cell is between the cells of those two, and so for
//    y. This holds for any registered cell, so a character the grid lags behind is found too.
//  * The nearest of ALL linked characters, when only one is at that distance, is Query's answer
//    if Query visits it: whatever else Query visits is farther. Query visits a leaf when its own
//    loose box and the root's hit the query box (the LEAFWALK argument above), and that is
//    tested here for the one character found.
//  * With nobody within r there is nothing for Query to keep, whatever it visits.
//  * Everything else declines: two characters at the nearest distance (the visit order decides),
//    a character registered above the leaves or in a leaf Query does not visit, a world whose
//    leaf boxes are not exact, a probe wider than two cells.
// Returns false (and writes nothing) when it declines; the caller then runs the leaf walk.
// ----------------------------------------------------------------------------

// Whether Query visits leaf cell `cell` for the query box `q`.
inline bool LeafVisited(const float* q, int32_t cell, float worldSize, int levels) {
    if (!LeafWalkExact(worldSize, levels)) return false;
    const int depth = levels - 1;
    const int32_t morton = cell - static_cast<int32_t>(((int64_t{1} << (2 * depth)) - 1) / 3);
    if (morton < 0) return false;   // above the leaves
    const float half = worldSize * 0.5f;
    if (!NodeHits(q, Node{0.0f, 0.0f, 0.0f, half, half, 0.0f, 0, 0})) return false;
    int ix = 0;
    int iy = 0;
    float e = half;
    for (int d = 0; d < depth; ++d) {
        ix |= ((morton >> (2 * d)) & 1) << d;
        iy |= ((morton >> (2 * d + 1)) & 1) << d;
        e = e * 0.5f;
    }
    const int n = 1 << depth;
    return AxisHits(q[0], q[3], static_cast<float>(2 * ix + 1 - n) * e, e) &&
           AxisHits(q[1], q[4], static_cast<float>(2 * iy + 1 - n) * e, e);
}

template <class P, class Slot>
bool QueryNear(typename P::Char** best, const float* point, float radius, typename P::Char* const* exclude,
               const Slot* slots, const PlacedEntry<typename P::Char>* entries, const NearIndex& index,
               float worldSize, int levels) {
    using Entry = PlacedEntry<typename P::Char>;
    if (!(radius >= 0.0f)) return false;
    float q[6];
    q[0] = point[0] - radius; q[1] = point[1] - radius; q[2] = point[2] - radius;
    q[3] = radius + point[0]; q[4] = radius + point[1]; q[5] = radius + point[2];

    const int32_t x0 = NearIndex::Cell(q[0]);
    const int32_t x1 = NearIndex::Cell(q[3]);
    const int32_t y0 = NearIndex::Cell(q[1]);
    const int32_t y1 = NearIndex::Cell(q[4]);
    if (x1 - x0 > 1 || y1 - y0 > 1) return false;

    const typename P::Char* skip = *exclude;
    float fr2 = radius * radius;
    int32_t found = -1;
    bool tie = false;
    for (int32_t cy = y0; cy <= y1; ++cy) {
        for (int32_t cx = x0; cx <= x1; ++cx) {
            for (int32_t i = index.head[NearIndex::Bucket(cx, cy)]; i >= 0; i = entries[i].next) {
                const Entry& e = entries[i];
                if (e.who == skip) continue;
                Math::Vector3 diff(e.x - point[0], e.y - point[1], e.z - point[2]);
                const float dsq = diff.Dot(diff).v;
                if (dsq < fr2) {
                    found = i;
                    fr2 = dsq;
                    tie = false;
                } else if (dsq == fr2 && found >= 0) {
                    tie = true;
                }
            }
        }
    }
    if (found < 0) {
        *best = nullptr;
        return true;
    }
    if (tie || !LeafVisited(q, slots[found].cell, worldSize, levels)) return false;
    *best = P::Get(slots[found]);
    return true;
}

}  // namespace CharGridNearest
