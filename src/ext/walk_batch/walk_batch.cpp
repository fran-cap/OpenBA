// src/ext/walk_batch/walk_batch.cpp -- see walk_batch.h. NOT RETAIL: ext.walk_batch (class A,
// docs/extensions/handins/WALKBATCH.md) and ext.walk_batch_grid (class B, handins/WALKGRID.md).
//
// graphics/*.h FIRST (as citizenai_executor.cpp): Volume.h's global `struct Rectangle` and
// <wingdi.h>'s `Rectangle()`.
#include "graphics/Mesh.h"                    // MeshInstance::_rootOnlyUpdates, RootAnimationOffset
#include "ext/walk_batch/walk_batch.h"
#include "ext/walk_batch/walk_batch_rules.h"

#include <cstdint>
#include <cstring>
#include <vector>

#include "math/Math.h"
#include "object/Internal.h"
#include "object/class_vptr.h"   // Object::ClassVptr (the vptr hint)
#include "Action/Action.h"
#include "Action/MoveTo.h"
#include "Action/walk_hot.h"                   // WALKHOT: the walker's record (the batched step without the node)
#include "Component/CharacterComponent.h"
#include "Component/CharacterDescription.h"
#include "Component/CharacterGrid.h"
#include "Component/ModelComponent.h"
#include "Game/GameUpdateLoop.h"               // GameUpdateLoop::_singleton (m_game, m_characterGrid)
#include "Game/Map.h"
#include "Game/terrain_sidecar.h"              // the terrain byte MoveTo::Execute reads (same mirror)
#include "ext/registry.h"                      // Ext::Ext().walk_batch (A: live) / .walk_batch_grid (B: locked)
#include "options.h"                           // Opt().movetickTrace (read once)
#include "stress_harness.h"                    // g_verifyOn / StressHarness_Verify (the shadows)

namespace Ext {
namespace WalkBatch {

long long g_batchedTicks = 0;
long long g_profTicks = 0;
long long g_profCalls = 0;
long long g_census[kCensusCount] = {};
CensusTypeRow g_censusTypes[kCensusTypeMax] = {};
int g_censusTypeCount = 0;
long long g_censusTypeOverflow = 0;

const char* CensusName(int why) {
    switch (why) {
    case kCensusBatch:      return "batched";
    case kCensusIdle:       return "idle";
    case kCensusUnplaced:   return "unplaced";
    case kCensusNullTop:    return "nulltop";
    case kCensusNotMoveTo:  return "notmoveto";
    case kCensusNotEntered: return "notentered";
    case kCensusChained:    return "chained";
    case kCensusOtherChar:  return "otherchar";
    case kCensusPathWait:   return "pathwait";
    case kCensusInDestCell: return "indestcell";
    case kCensusShortPath:  return "shortpath";
    case kCensusPathDone:   return "pathdone";
    case kCensusFollow:     return "follow";
    default:                return "?";
    }
}

void CensusReset() {
    for (int i = 0; i < kCensusCount; ++i) g_census[i] = 0;
    g_censusTypeCount = 0;
    g_censusTypeOverflow = 0;
}

namespace {

int s_traceOn = -1;            // BANISHED_MOVETICK_TRACE, read once (as the move tick does)
unsigned s_frameSerial = 0;    // bumped at the first batched iteration of a frame (the shadow's key)

bool TraceOn() {
    if (s_traceOn < 0) {
        const char* e = Opt().movetickTrace;
        s_traceOn = (e && e[0] && e[0] != '0') ? 1 : 0;
    }
    return s_traceOn == 1;
}

// The fields one batched tick writes, as a value (the COMPPROF=4 shadow saves them, runs the
// batched step, restores them and runs the real tick on the live object).
struct Fields {
    Math::Vector3 pos;   // model +0x158
    float yaw;           // model +0x168
    float speed;        // CharacterComponent +0x38 (the speed Execute stores)
    bool  steering;        // +0x28 (UpdateFacing clears it)
    Math::Vector3 dir;   // +0x2C (UpdateFacing)
    float targetHeading;        // +0x3C (UpdateFacing)
    int32_t pathIndex;   // MoveTo +0x60
};

Fields Read(const CharacterComponent* self, const ModelComponent* model, const MoveTo* mv) {
    Fields f;
    f.pos = model->transform.translation;
    f.yaw = model->yaw;
    f.speed = self->moveSpeedScale;
    f.steering = self->steeredByMover;
    f.dir = self->moveDirection;
    f.targetHeading = self->targetHeading;
    f.pathIndex = mv->pathIndex;
    return f;
}

void Write(CharacterComponent* self, ModelComponent* model, MoveTo* mv, const Fields& f) {
    model->transform.translation = f.pos;
    model->yaw = f.yaw;
    self->moveSpeedScale = f.speed;
    self->steeredByMover = f.steering;
    self->moveDirection = f.dir;
    self->targetHeading = f.targetHeading;
    mv->pathIndex = f.pathIndex;
    WalkHot::Drop(self);   // [WALKHOT] the undo may take a waypoint back
}

inline uint32_t Bits(float v) { uint32_t b; std::memcpy(&b, &v, sizeof b); return b; }

// The decision. Returns the MoveTo whose walking branch this tick is, or null (the real tick
// runs). Every test reads what the executor / Execute would read first, in their order, and
// nothing a declined tick would not read.
// kWhy (the COMPPROF=2 census only, CensusTick below): *why = the Census reason of the
// exit taken. Eligible<false> is the batched tick's decision, with no store.
template <bool kWhy = false>
MoveTo* Eligible(CharacterComponent* self, int* curCellOut, int* destCellOut, int* why = nullptr) {
    // The move tick's head: the executor runs only for a non-empty stack, and the tail only
    // for a placed character. Neither an idle character nor an unplaced one is batched.
    const int32_t cur = self->actionStack.current;
    if (cur < 0) {
        if constexpr (kWhy) *why = kCensusIdle;
        return nullptr;
    }
    if (self->characterIndex < 0) {
        if constexpr (kWhy) *why = kCensusUnplaced;
        return nullptr;
    }
    // The executor's top entry (ActionStack::Execute): a null slot pops, a node not yet
    // entered runs its precheck, a chain runs every node -- all real ticks. Batched: one
    // entered MoveTo, alone, that moves this character.
    Action* top = self->actionStack.actions[cur].Get();
    if (top == nullptr) {
        if constexpr (kWhy) *why = kCensusNullTop;
        return nullptr;
    }
    if (*reinterpret_cast<const void* const*>(top) != Object::ClassVptr<MoveTo>::Get()) {  // CAST-OK: vslot (MoveTo is final: the vptr names the class)
        if constexpr (kWhy) *why = kCensusNotMoveTo;
        return nullptr;
    }
    MoveTo* mv = static_cast<MoveTo*>(top);
    if (!mv->_status) {
        if constexpr (kWhy) *why = kCensusNotEntered;
        return nullptr;
    }
    if (mv->_next.Get() != nullptr) {
        if constexpr (kWhy) *why = kCensusChained;
        return nullptr;
    }
    if (mv->character.Get() != self) {
        if constexpr (kWhy) *why = kCensusOtherChar;
        return nullptr;
    }
    // MoveTo::Execute's own branch tests (walk_batch_rules.h DecideWalk).
    const int32_t pathIndex = mv->pathIndex;
    if (pathIndex < 0) {   // kPathWait (read before the map, as Execute)
        if constexpr (kWhy) *why = kCensusPathWait;
        return nullptr;
    }
    const Map* map = GameUpdateLoop::_singleton->m_game;
    const Math::Vector3& at = self->modelComponent->transform.translation;
    const int mapSize = map->size;
    const int destCell = WorldToCell(mapSize, mv->destination.x, mv->destination.y);
    const int curCell = WorldToCell(mapSize, at.x, at.y);
    const Decline d = DecideWalk(pathIndex, mv->pathCount, curCell, destCell, mv->isFollowing);
    if (d != kBatch) {
        if constexpr (kWhy) *why = kCensusPathWait + (d - kPathWait);
        return nullptr;
    }
    if constexpr (kWhy) *why = kCensusBatch;
    *curCellOut = curCell;
    *destCellOut = destCell;
    return mv;
}

static_assert(kCensusFollow - kCensusPathWait == kFollow - kPathWait &&
              kCensusCount - kCensusPathWait == kDeclineCount - kPathWait,
              "Census's last rows are Decline's, in its order");

// The census (COMPPROF=2): the reason of this intermediate tick, read before the tick as
// the batched decision reads it, and for a declined top that is not one lone MoveTo the type
// of the node that declined it (the top, or a chained MoveTo's next node).
void CensusType(uint32_t typeId, int why, bool walkChain) {
    for (int i = 0; i < g_censusTypeCount; ++i) {
        if (g_censusTypes[i].typeId == typeId && g_censusTypes[i].why == why) {
            ++g_censusTypes[i].ticks;
            if (walkChain) ++g_censusTypes[i].walkChain;
            return;
        }
    }
    if (g_censusTypeCount >= kCensusTypeMax) {
        ++g_censusTypeOverflow;
        return;
    }
    CensusTypeRow& r = g_censusTypes[g_censusTypeCount++];
    r.typeId = typeId;
    r.why = why;
    r.ticks = 1;
    r.walkChain = walkChain ? 1 : 0;
}

void CensusTick(CharacterComponent* self) {
    int curCell = -1, destCell = -1, why = kCensusBatch;
    Eligible<true>(self, &curCell, &destCell, &why);
    ++g_census[why];
    if (why != kCensusNotMoveTo && why != kCensusChained && why != kCensusNotEntered) return;
    const Action* top = self->actionStack.actions[self->actionStack.current].Get();
    // walkChain: the chain holds a traversing MoveTo (char_prof.h's walk class).
    bool walkChain = false;
    const uint32_t tidMoveTo = MoveTo::TypeId();
    for (const Action* n = top; n; n = n->_next.Get()) {
        if (n->Type() == tidMoveTo) {
            walkChain = static_cast<const MoveTo*>(n)->pathIndex >= 0;
            break;
        }
    }
    const Action* named = (why == kCensusChained) ? top->_next.Get() : top;
    CensusType(named->Type(), why, walkChain);
}

// One batched tick: MoveTo::Execute's walking branch, then the move tick's tail with the
// root-only flag set, minus the trig / rotation store and the Geometry push. kPlace
// (ext.walk_batch) ends with the faithful tail's Place; without it (ext.walk_batch_grid) the
// grid keeps the walker's cell of its last real tick.
// kHot ([WALKHOT], Action/walk_hot.h): `hot` is the character's live record; the MoveTo's
// values come from it and the MoveTo is touched at a waypoint only. Without it the step reads
// the MoveTo and builds the record for the next tick.
template <bool kPlace, bool kHot>
void Step(CharacterComponent* self, MoveTo* mv, int curCell, WalkHot::Record* hot) {
    Map* map = GameUpdateLoop::_singleton->m_game;
    // ---- MoveTo::Execute 0x1400c8570, case 2, not in the destination cell -------------
    const uint8_t terrainType = TerrainSidecar::Get(map->cells.GetData(), map->cells.GetSize(), curCell);
    const CharacterDescription* mdesc = kHot ? hot->description : mv->description;   // MoveTo +0x30
    const float cellSpeed = TerrainSpeed(terrainType, mdesc->_fastSpeed, mdesc->_fastestSpeed);
    // character->+0x38 (character == self)
    self->moveSpeedScale = cellSpeed * (kHot ? hot->speedMultiplier : mv->speedMultiplier);
    if (curCell == (kHot ? hot->waypoint : mv->path[mv->pathIndex])) {
        mv->pathIndex = mv->pathIndex + 1;
        if constexpr (kHot) WalkHot::g_table.Advance(hot);
        mv->UpdateFacing();                                // 0x1400c8d20, the real body
    }
    if constexpr (WalkHot::kWalkHot && !kHot) WalkHot::g_table.Build(self, mv);
    // ---- the tail, rootOnly set (citizenai_executor.cpp:340-409, 470-577) -------------
    ModelComponent* model = self->modelComponent.Get();
    const float fx = model->transform.translation.x;
    const float fy = model->transform.translation.y;
    const float fz = model->transform.translation.z;
    const CharacterDescription* desc = self->characterDescription;
    float fVar14 = Heading(self->targetHeading, model->yaw, desc->_headingOffset, desc->_turnFilter);
    const Math::Vector3 root = model->meshInstance.RootAnimationOffset();
    const float speed = RootSpeed(root.x, root.y, root.z, self->moveSpeedScale);
    const Pos p = StepPos(fx, fy, fz, speed, self->moveDirection.x, self->moveDirection.y,
                          self->moveDirection.z, desc->_forceHeight, desc->_height);
    fVar14 = fVar14 + desc->_headingOffset;
    model->transform.translation.x = p.x;
    model->transform.translation.y = p.y;
    model->transform.translation.z = p.z;
    model->yaw = fVar14;
    // kPlace: the faithful tail's last call, same index, same model state (the tail's Geometry
    // push in between does not touch what Place reads). Without it: the class B grid lag.
    if constexpr (kPlace)
        GameUpdateLoop::_singleton->m_characterGrid->Place(self->characterIndex);
    else
        CharacterGrid::NoteUnplaced(self->characterIndex, p.x, p.y, p.z);   // [GRIDPOS] the query's copy
}

// ---- the shadows (BANISHED_STRESS_COMPPROF=4) -------------------------------------------
// "The grid cell the batch would have left this character in": the cell of its last real
// Place (the frame's first batched tick takes the cell the grid holds, which the last real
// tick placed), per grid index, keyed with the frame.
struct GridMemo { unsigned serial; int32_t cell; const CharacterComponent* who; };
std::vector<GridMemo> s_gridMemo;

int32_t GridCell(int idx) {
    const CharacterGrid* grid = GameUpdateLoop::_singleton->m_characterGrid;
    if (idx < 0 || idx >= grid->slots._size) return -1;
    return grid->slots[idx].cell;
}

GridMemo& MemoFor(const CharacterComponent* self) {
    const size_t i = static_cast<size_t>(self->characterIndex);
    if (i >= s_gridMemo.size()) s_gridMemo.resize(i + 256, GridMemo{ 0, -1, nullptr });
    GridMemo& m = s_gridMemo[i];
    if (m.serial != s_frameSerial || m.who != self)
        m = GridMemo{ s_frameSerial, GridCell(self->characterIndex), self };
    return m;
}

// The tick under the shadow. Every tick is the real one (the sim stays the faithful sim);
// a tick the batch would take is first computed by the batched step on the live object,
// read back and undone, then the real tick runs and the two results are compared.
//   WalkBatchSim   detail bit 0  a position component differs by more than 1e-4
//                         bit 1  the position bits differ at all
//                         bit 2  yaw, +0x38, +0x2C, +0x3C, +0x28 or the path index bits differ
//                  expected 0 mismatches: the batched step is retail's arithmetic.
//   WalkBatchSpan  a batched tick whose real tick did something else (the stack changed, an
//                  arrival, a pop): expected 0, that is what the decline rule is for.
//   WalkBatchGrid  the real tick moved the character to another grid cell than the one the
//                  batch would have left it in. kPlace (ext.walk_batch): the batch places it
//                  too, expected 0. Without it (ext.walk_batch_grid): the reference is retail's
//                  Place (the real tick's) against the cell of the walker's last real Place,
//                  expected nonzero -- the class B evidence.
template <bool kPlace>
bool TickShadow(CharacterComponent* self, const System::Time* time) {
    int curCell = -1, destCell = -1;
    MoveTo* mv = Eligible(self, &curCell, &destCell);
    if (mv == nullptr) {
        self->Tick(time);   // the real tick; the batch's grid cell is now the real one
        if (self->characterIndex >= 0) {
            GridMemo& m = MemoFor(self);
            m.cell = GridCell(self->characterIndex);
        }
        return true;
    }
    ++g_batchedTicks;
    ModelComponent* model = self->modelComponent.Get();
    GridMemo& memo = MemoFor(self);
    int32_t batchCell = memo.cell;
    const Fields before = Read(self, model, mv);
    // [WALKHOT] a live record is checked first (shadow WalkHot), then the step is the one the
    // unshadowed tick takes: from the record when there is one. Write below drops it.
    WalkHot::Record* hot = nullptr;
    if constexpr (WalkHot::kWalkHot) {
        if (WalkHot::Verify(self)) hot = WalkHot::g_table.Find(self);
    }
    if (hot != nullptr) Step<kPlace, true>(self, mv, curCell, hot);
    else Step<kPlace, false>(self, mv, curCell, nullptr);
    // kPlace: Step placed the character itself; the real tick's Place below then sees the same
    // rect (memo hit) unless the positions differ (WalkBatchSim bit 1). Without it the batch
    // left the grid alone: batchCell stays the last real Place's cell.
    if constexpr (kPlace) batchCell = GridCell(self->characterIndex);
    const Fields batched = Read(self, model, mv);
    // [GRIDPOS] the position the step left with the grid, before the real tick's Place replaces it.
    StressHarness_Verify("GridPosStep", CharacterGrid::PositionMatches(self->characterIndex, batched.pos), 0);
    Write(self, model, mv, before);
    const int32_t cur0 = self->actionStack.current;
    self->Tick(time);
    // The real tick may have popped the MoveTo (it must not have: WalkBatchSpan).
    const bool sameTop = self->actionStack.current == cur0 &&
                         self->actionStack.actions[cur0].Get() == mv;
    StressHarness_Verify("WalkBatchSpan", sameTop, sameTop ? 0 : 1);
    if (!sameTop) return true;
    const Fields real = Read(self, model, mv);
    long long detail = 0;
    const float dx = real.pos.x - batched.pos.x, dy = real.pos.y - batched.pos.y,
                dz = real.pos.z - batched.pos.z;
    const float tol = 1e-4f;
    if (!(dx <= tol && dx >= -tol) || !(dy <= tol && dy >= -tol) || !(dz <= tol && dz >= -tol))
        detail |= 1;
    if (std::memcmp(&real.pos, &batched.pos, sizeof real.pos) != 0) detail |= 2;
    if (Bits(real.yaw) != Bits(batched.yaw) || Bits(real.speed) != Bits(batched.speed) ||
        std::memcmp(&real.dir, &batched.dir, sizeof real.dir) != 0 ||
        Bits(real.targetHeading) != Bits(batched.targetHeading) || real.steering != batched.steering ||
        real.pathIndex != batched.pathIndex)
        detail |= 4;
    StressHarness_Verify("WalkBatchSim", detail == 0, detail);
    const int32_t realCell = GridCell(self->characterIndex);
    StressHarness_Verify("WalkBatchGrid", realCell == batchCell, realCell == batchCell ? 0 : 1);
    // kPlace: the batch's own Place is the new reference cell. Without it memo.cell stays (the
    // batch would not have placed the walker).
    if constexpr (kPlace) memo.cell = batchCell;
    return true;
}

// Tick / TickGrid's body.
template <bool kPlace>
[[gnu::always_inline]] inline bool TickImpl(CharacterComponent* self, const System::Time* time) {
    if (g_verifyOn) return TickShadow<kPlace>(self, time);
    int curCell = -1, destCell = -1;
    if constexpr (WalkHot::kWalkHot) {
        // [WALKHOT] a live record answers every test of Eligible but two: the follow flag and
        // the destination cell (a declined tick runs in full, as below).
        WalkHot::Record* hot = WalkHot::g_table.Find(self);
        if (hot != nullptr) {
            if (hot->isFollowing) return false;
            const int mapSize = GameUpdateLoop::_singleton->m_game->size;
            const Math::Vector3& at = self->modelComponent->transform.translation;
            destCell = WorldToCell(mapSize, hot->destX, hot->destY);
            curCell = WorldToCell(mapSize, at.x, at.y);
            if (curCell == destCell) return false;
            ++g_batchedTicks;
            Step<kPlace, true>(self, hot->node, curCell, hot);
            return true;
        }
    }
    MoveTo* mv = Eligible(self, &curCell, &destCell);
    if (mv == nullptr) return false;
    ++g_batchedTicks;
    Step<kPlace, false>(self, mv, curCell, nullptr);
    return true;
}

// TickCharacter / TickCharacterGrid's body: it calls the public Tick / TickGrid, as
// TickCharacter always called Tick.
template <bool kPlace>
[[gnu::always_inline]] inline bool TickOf(CharacterComponent* self, const System::Time* time) {
    if constexpr (kPlace) return Tick(self, time);
    else return TickGrid(self, time);
}

template <bool kPlace>
[[gnu::always_inline]] inline void TickCharacterImpl(CharacterComponent* self, const System::Time* time) {
    if (g_compProfOn >= 2) {
        CensusTick(self);   // the decline census, before the tick and outside its bracket
        // As entitylist.cpp's TickOneComponent profiling arm (same brackets, same order).
        const int slot = CompProf_BeginKind(self, 1);
        const int charTok = CharProf_Begin(self, slot);
        const long long q0 = CompProf_Now();
        const bool batched = TickOf<kPlace>(self, time);
        if (!batched) self->Tick(time);
        const long long dt = CompProf_Now() - q0;
        CharProf_End(charTok, dt);
        CompProf_End(slot, dt);
        if (batched) { g_profTicks += dt; ++g_profCalls; }
        return;
    }
    if (!TickOf<kPlace>(self, time)) self->Tick(time);
}

}  // namespace

int g_frameWalk = kWalkFaithful;

void BeginFrame() {
    // Both rows, once per frame. ext.walk_batch_grid's value is the game's (class B: the
    // registry keeps the value the game was locked with); it implies the batch on its own.
    const ::Ext::Extensions& x = ::Ext::Ext();
    g_frameWalk = TraceOn() ? kWalkFaithful
                : x.walk_batch_grid ? kWalkNoPlace
                : x.walk_batch ? kWalkPlace
                : kWalkFaithful;
    ++s_frameSerial;   // the shadow's frame key (a frame's batched ticks share it)
}

bool Tick(CharacterComponent* self, const System::Time* time) { return TickImpl<true>(self, time); }

bool TickGrid(CharacterComponent* self, const System::Time* time) { return TickImpl<false>(self, time); }

void TickCharacter(CharacterComponent* self, const System::Time* time) {
    TickCharacterImpl<true>(self, time);
}

void TickCharacterGrid(CharacterComponent* self, const System::Time* time) {
    TickCharacterImpl<false>(self, time);
}

}  // namespace WalkBatch
}  // namespace Ext
