#pragma once
// ============================================================================
// src/game/Component/CharacterGrid.h — B.4 COMP-a
//
// The character spatial hash at GameUpdateLoop+0x88 (`m_characterGrid`): a loose
// implicit quadtree over every live CharacterComponent. Retail has no vtable and
// no reflected name for it (MemAlloc(0x60, 8) in the world load); the name is the
// GameUpdateLoop member's. Its members are the bodies charmanager.cpp ports:
//   0x1400183f0 Register   0x140018560 Release   0x140018660 Place
//   0x140018c40 Link       0x140018d00 Unlink
// Layout read off those bodies' disassembly (see charmanager.cpp); the slot and
// free-list arrays are Collection::Array headers {data, int count, int capacity}.
//
// Implicit-quadtree layout: a node's children are 4i+1..4i+4, parent = (i-1)>>2,
// level-L base = (4^L-1)/3.
// ============================================================================

#include <cstdint>
#include <cstddef>
#include <vector>                     // [GRIDPOS] the placed positions (s_placed)
#include "object/Internal.h"
#include "collection/Collection.h"   // Collection::Array (the five arrays)
#include "Component/charactergrid_near_index.h"   // [NEARINDEX] PlacedEntry, NearIndex

class CharacterComponent;   // Component/CharacterComponent.h
class ModelComponent;       // Component/ModelComponent.h
template <class T> struct RawArray;   // Action/PathSearch.h
namespace Math { class Scalar; class Vector3; }

// One slot per registered character (0x18 bytes, indexed by the character index
// CharacterComponent+0x40 holds).
struct CharacterGridSlot {
    Object::InternalPtr<CharacterComponent> character;  // +0x00
    int32_t prev;                                        // +0x08 circular list within a cell
    int32_t next;                                        // +0x0C
    int32_t cell;                                        // +0x10 global cell index (-1 = none)
    uint8_t _pad14[4];                                   // +0x14
};
static_assert(sizeof(CharacterGridSlot) == 0x18, "slot stride 0x18 (0x140018c40)");
static_assert(offsetof(CharacterGridSlot, character) == 0x0, "CharacterGridSlot::character");
static_assert(offsetof(CharacterGridSlot, _pad14) == 0x14, "CharacterGridSlot::_pad14");
static_assert(offsetof(CharacterGridSlot, prev) == 0x08, "CharacterGridSlot::prev @ +0x08");
static_assert(offsetof(CharacterGridSlot, next) == 0x0C, "CharacterGridSlot::next @ +0x0C");
static_assert(offsetof(CharacterGridSlot, cell) == 0x10, "CharacterGridSlot::cell @ +0x10");

class CharacterGrid {
public:
    // ---- members (retail addresses) ----
    int64_t Register(Object::InternalPtr<CharacterComponent>* character);   // 0x1400183f0
    void    Release(int index);                                            // 0x140018560
    void    Place(int index);                                              // 0x140018660
    void    Link(int index);                                               // 0x140018c40
    void    Unlink(int index);                                             // 0x140018d00
    // 0x140092260: the character nearest `point` within `radius` (type filter `typeId`,
    // 0 = none; `exclude` skipped) into `best` (action_pf_roots_misc.cpp).
    void    QueryNearestCharacter(CharacterComponent** best, const float* point, const Math::Scalar* radius,
                                  int typeId, CharacterComponent* const* exclude) const;
    // BESTTARGET: retail's walker body of 0x140092260, kept for the COMPPROF=4 shadow and as
    // the fallback; QueryNearestCharacter runs the byte-identical fast walk
    // (Component/charactergrid_nearest.h).
    void    QueryNearestCharacterRetail(CharacterComponent** best, const float* point,
                                        const Math::Scalar* radius, int typeId,
                                        CharacterComponent* const* exclude) const;
    // LEAFWALK (charmanager.cpp): true while every character linked into this grid sits in a
    // leaf cell (depth levels - 1), the precondition of CharGridNearest::QueryLeaves. Kept by
    // Link / Unlink in a port-side tally (no field: the class is retail's 0x60 bytes).
    bool    AllLinkedAtLeaves() const;
    // 0x140092990: every character within `radius` of `pos` (type filter `typeId`) appended
    // to `outArr`; *out = 0 (citizen_updatehealth.cpp).
    void*   RadiusQuery(void** out, float* pos, float* radius, int typeId,
                        RawArray<CharacterComponent*>* outArr) const;

    float              worldSize;         // +0x00 full world extent in world units
    float              centerX;           // +0x04 worldSize / 2
    float              centerY;           // +0x08
    int32_t            levels;            // +0x0C quadtree depth
    Collection::Array<CharacterGridSlot> slots;      // +0x10 the character slots (count +0x18, capacity +0x1C)
    Collection::Array<int32_t>     freeList;          // +0x20 recycled character indices (count +0x28, capacity +0x2C)
    Collection::Array<int32_t>     cellHead;          // +0x30 per cell: the head character index, -1 = empty
    Collection::Array<int32_t>     levelOffsets;      // +0x40 the first cell of each level, (4^L-1)/3
    Collection::Array<int32_t>     cellOccupancy;     // +0x50 per cell: characters in its subtree

    // 0x1400182b0 (Load 0x1400970dc, worldSize 2048): the qword zero stores over
    // +0x04..+0x5F (the five Arrays' ctors), the scalars, then the level table and the
    // two 0x5555-cell arrays (gameupdateloop_load.cpp).
    explicit CharacterGrid(float worldSize);
    // The port-only seed (charmanager_seed.cpp): every field zero, as its memset was.
    CharacterGrid() : worldSize(0.0f), centerX(0.0f), centerY(0.0f), levels(0) {
        NearForget(this);   // [NEARINDEX] port-side
    }
    // 0x140018220: the five ~Array, +0x50 down to +0x10 (reverse declaration order; trivial
    // elements: MemFree, data = 0, the size + capacity qword = 0). Retail has no body; the
    // port's (charmanager.cpp) only drops this grid's LEAFWALK tally entry and its NEARINDEX.
    ~CharacterGrid();

    // [GRIDPOS -- faithful perf work, exact] one entry per character index (port-side, no
    // retail state; charmanager.cpp). Two uses:
    //  * Place's memo (PERF 2026-09-05): the cell is a function of (x, y, radius), so a Place
    //    with the same character and the same three values has nothing to move. A radius of
    //    kNoRadius never matches: the next Place computes the cell.
    //  * the position the nearest-character query scores: x / y / z are the bits of the
    //    character's modelComponent->transform.translation, so the query does not follow
    //    slot -> character -> model for each candidate.
    // THE INVARIANT: every write of a linked character's model translation is followed, before
    // the next query, by one of
    //  * Place               the move ticks end with it, and Register calls it;
    //  * NoteUnplaced        ext.walk_batch_grid's tick, which leaves the cell alone;
    //  * PositionWritten     a write outside the tick: ModelComponent::SetTransformFromYaw and
    //                        the boat's State0Enter. A model whose entity is no linked character
    //                        (a building, a spawn not registered yet) costs the lookup only;
    //  * PositionsLoaded     ModelComponent::Persist on load, where the entity's components are
    //                        not all there yet: the next query reads every position again.
    // The other writers of a model's transform place natural resources, raw materials,
    // tombstones and buildings, none of which carries a CharacterComponent.
    // A debug build stops at a query that scores a position the model does not have
    // (CheckPosition, in the leaf walk it runs beside the index); COMPPROF=4 checks every
    // linked entry at each query (shadow GridPos) and the batched step's own note (shadow
    // GridPosStep).
    //
    // [NEARINDEX -- faithful perf work, exact] the same entries, in buckets by position
    // (charactergrid_near_index.h), so the query reads the characters near its point only.
    // The index is one grid's at a time (s_nearGrid): the first query of a grid builds it from
    // the slots, and from then on every linked character is in it, in the bucket of the x / y
    // its entry holds. Place, NoteUnplaced and Release keep that; a Place in another grid, the
    // destructor and a constructor at the same address drop the index.
    using PlacedPos = CharGridNearest::PlacedEntry<CharacterComponent>;
    static constexpr float kNoRadius = -1.0f;

    static const PlacedPos* Positions() { return s_placed.data(); }
    static const CharGridNearest::NearIndex& Near() { return s_near; }
    // `index` is a registered character's: Register ran Place, so the entry exists.
    static void NoteUnplaced(int index, float x, float y, float z) {
        PlacedPos& p = s_placed[static_cast<size_t>(index)];
        p.x = x;
        p.y = y;
        p.z = z;
        p.radius = kNoRadius;
        if (p.bucket != CharGridNearest::NearIndex::BucketOf(x, y)) NearMoved(index);
    }
    static void PositionWritten(const ModelComponent* model);
    static void PositionsLoaded() { s_placedStale = true; }
    void        RefreshPositions() const {
        if (s_placedStale || s_nearGrid != this) ReadPositions();
    }
    bool        PositionsMatch() const;                       // the GridPos shadow: every linked entry
    static bool PositionMatches(int index, const Math::Vector3& pos);
#ifdef _DEBUG
    static void CheckPosition(const CharacterComponent* who, int index);   // aborts on a mismatch
#endif

private:
    void ReadPositions() const;
    static void NearMoved(int index);                  // an indexed entry's x / y left its bucket
    static void NearDrop();                            // no grid is indexed
    static void NearForget(const CharacterGrid* grid) {
        if (s_nearGrid == grid) NearDrop();
    }
    static std::vector<PlacedPos> s_placed;   // charmanager.cpp
    static bool s_placedStale;
    static CharGridNearest::NearIndex s_near;
    static const CharacterGrid* s_nearGrid;   // the grid s_near holds, nullptr = none
};

static_assert(sizeof(CharacterGrid) == 0x60, "CharacterGrid is MemAlloc(0x60, 8)");
static_assert(offsetof(CharacterGrid, worldSize) == 0x00, "CharacterGrid::worldSize @ +0x00");
static_assert(offsetof(CharacterGrid, centerX) == 0x04, "CharacterGrid::centerX @ +0x04");
static_assert(offsetof(CharacterGrid, centerY) == 0x08, "CharacterGrid::centerY @ +0x08");
static_assert(offsetof(CharacterGrid, levels) == 0x0C, "CharacterGrid::levels @ +0x0C");
static_assert(offsetof(CharacterGrid, slots) == 0x10, "CharacterGrid::slots @ +0x10");
static_assert(offsetof(CharacterGrid, slots) + offsetof(Collection::Array<int32_t>, _size) == 0x18, "CharacterGrid +0x18");
static_assert(offsetof(CharacterGrid, slots) + offsetof(Collection::Array<int32_t>, _capacity) == 0x1C, "CharacterGrid +0x1C");
static_assert(offsetof(CharacterGrid, freeList) == 0x20, "CharacterGrid::freeList @ +0x20");
static_assert(offsetof(CharacterGrid, freeList) + offsetof(Collection::Array<int32_t>, _size) == 0x28, "CharacterGrid +0x28");
static_assert(offsetof(CharacterGrid, freeList) + offsetof(Collection::Array<int32_t>, _capacity) == 0x2C, "CharacterGrid +0x2C");
static_assert(offsetof(CharacterGrid, cellHead) == 0x30, "CharacterGrid::cellHead @ +0x30");
static_assert(offsetof(CharacterGrid, cellHead) + offsetof(Collection::Array<int32_t>, _size) == 0x38, "CharacterGrid +0x38");
static_assert(offsetof(CharacterGrid, cellHead) + offsetof(Collection::Array<int32_t>, _capacity) == 0x3C, "CharacterGrid +0x3C");
static_assert(offsetof(CharacterGrid, levelOffsets) == 0x40, "CharacterGrid::levelOffsets @ +0x40");
static_assert(offsetof(CharacterGrid, levelOffsets) + offsetof(Collection::Array<int32_t>, _size) == 0x48, "CharacterGrid +0x48");
static_assert(offsetof(CharacterGrid, levelOffsets) + offsetof(Collection::Array<int32_t>, _capacity) == 0x4C, "CharacterGrid +0x4C");
static_assert(offsetof(CharacterGrid, cellOccupancy) == 0x50, "CharacterGrid::cellOccupancy @ +0x50");
static_assert(offsetof(CharacterGrid, cellOccupancy) + offsetof(Collection::Array<int32_t>, _size) == 0x58, "CharacterGrid +0x58");
static_assert(offsetof(CharacterGrid, cellOccupancy) + offsetof(Collection::Array<int32_t>, _capacity) == 0x5C, "CharacterGrid +0x5C");
