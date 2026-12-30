#pragma once
// ============================================================================
// src/game/Component/charactergrid_near_index.h -- NEARINDEX (perf, exact, port-side)
//
// The linked characters of the CharacterGrid in buckets of kCell units, keyed by where they
// ARE (the grid's copy of the model translation, GRIDPOS), not by the 16-unit cell they are
// registered in. A 0.5 probe reads one or two buckets per axis and about four characters where
// the leaf walk scores about a hundred. charactergrid_nearest.h's QueryNear has the query and
// the argument that its answer is retail's; charmanager.cpp keeps the index.
//
// The buckets wrap: a bucket also holds the characters kSide cells away on either axis. They
// cost a distance test each and never a wrong answer, and two neighbouring cells are never the
// same bucket.
// ============================================================================
#include <cstddef>
#include <cstdint>

namespace CharGridNearest {

// One entry per character index (CharacterGrid::PlacedPos).
template <class C>
struct PlacedEntry {
    const C* who;
    float x, y, z;
    float radius;
    int32_t bucket;   // the bucket of (x, y) while the entry is in the index, else -1
    int32_t next;     // the next entry of the bucket, -1 = the last
};

struct NearIndex {
    static constexpr int kSide = 64;         // buckets per axis (a power of two): 16 KB of heads
    static constexpr float kPerUnit = 0.5f;  // cells of 2 units
    static constexpr float kBias = 4096.0f;
    static constexpr float kLast = 8191.0f;

    int32_t head[kSide * kSide];

    // The cell of a coordinate. Never decreasing in v, the clamped ends included, and every
    // step (multiply, add, truncate) rounds the same way for the same input: v <= w gives
    // Cell(v) <= Cell(w). QueryNear needs nothing else of it. A NaN is in cell 0.
    static int32_t Cell(float v) {
        float c = v * kPerUnit + kBias;
        c = c > 0.0f ? c : 0.0f;
        c = c < kLast ? c : kLast;
        return static_cast<int32_t>(c);
    }
    static int32_t Bucket(int32_t cx, int32_t cy) { return (cx & (kSide - 1)) + (cy & (kSide - 1)) * kSide; }
    static int32_t BucketOf(float x, float y) { return Bucket(Cell(x), Cell(y)); }

    void Clear() {
        for (int32_t& h : head) h = -1;
    }

    // `index` is not in the index.
    template <class C>
    void Link(PlacedEntry<C>* entries, int index) {
        PlacedEntry<C>& e = entries[index];
        const int32_t b = BucketOf(e.x, e.y);
        e.bucket = b;
        e.next = head[b];
        head[b] = index;
    }

    // `index` is in the index. The bucket's list is short (characters within 2 units).
    template <class C>
    void Unlink(PlacedEntry<C>* entries, int index) {
        PlacedEntry<C>& e = entries[index];
        int32_t* at = &head[e.bucket];
        while (*at != index) at = &entries[*at].next;
        *at = e.next;
        e.bucket = -1;
        e.next = -1;
    }
};

}  // namespace CharGridNearest
