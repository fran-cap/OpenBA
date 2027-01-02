// src/game/Action/walk_hot.cpp -- WALKHOT [NON-RETAIL side table, IDENTICAL reads]. The record,
// the sync rules and the writer list are in walk_hot.h.
#include "Action/walk_hot.h"

#include <cstddef>

#include "object/class_vptr.h"   // Object::ClassVptr (the vptr names a MoveTo)
#include "Action/Action.h"
#include "Action/MoveTo.h"
#include "Component/CharacterComponent.h"
#include "Component/CharacterDescription.h"
#include "Component/ModelComponent.h"
#include "Game/GameUpdateLoop.h"      // GameUpdateLoop::_singleton (m_game)
#include "Game/Map.h"
#include "Game/terrain_sidecar.h"     // the terrain byte MoveTo::Execute reads
#include "ext/walk_batch/walk_batch_rules.h"   // WorldToCell / TerrainSpeed: MoveTo::Execute's arithmetic, tested
#include "stress_harness.h"           // g_verifyOn / StressHarness_Verify (the shadows)

namespace WalkHot {

Table g_table;

namespace {

// The only ActionStack is the one a CharacterComponent embeds (it has no copy), so a stack's
// address names its character.
static_assert(offsetof(CharacterComponent, actionStack) == 0x48, "DropStack: the stack's character");

const CharacterComponent* OwnerOf(const ActionStack* stack) {
    const char* at = reinterpret_cast<const char*>(stack);   // CAST-OK: container_of (the stack is embedded at +0x48)
    return reinterpret_cast<const CharacterComponent*>(at - offsetof(CharacterComponent, actionStack));   // CAST-OK: container_of
}

MoveTo* LoneMoveOf(const CharacterComponent* self) {
    return LoneMove<MoveTo>(self, [](const Action* top) {
        return *reinterpret_cast<const void* const*>(top) == Object::ClassVptr<MoveTo>::Get();   // CAST-OK: vslot (MoveTo is final: the vptr names the class)
    });
}

// The executor's whole effect on a live record: the one node is entered and alone, so
// ActionStack::Execute is its MoveTo::Execute (0x1400c8570), which returns 1 on the walking
// branch of case 2. Same reads, same arithmetic, same order, the values of the MoveTo from the
// record. False = the character stands in the destination cell: nothing was written.
bool WalkHit(CharacterComponent* self, Record* r) {
    Map* map = GameUpdateLoop::_singleton->m_game;
    const Math::Vector3& at = self->modelComponent->transform.translation;
    const int mapSize = map->size;
    const int destCell = Ext::WalkBatch::WorldToCell(mapSize, r->destX, r->destY);
    const int curCell = Ext::WalkBatch::WorldToCell(mapSize, at.x, at.y);
    if (curCell == destCell) return false;
    const uint8_t terrainType = TerrainSidecar::Get(map->cells.GetData(), map->cells.GetSize(), curCell);
    const CharacterDescription* description = r->description;
    float speed;
    if (r->isFollowing) {
        speed = description->_slowSpeed;
    } else {
        speed = Ext::WalkBatch::TerrainSpeed(terrainType, description->_fastSpeed, description->_fastestSpeed);
    }
    self->moveSpeedScale = speed * r->speedMultiplier;
    if (curCell == r->waypoint) {
        MoveTo* move = r->node;
        move->pathIndex = move->pathIndex + 1;
        g_table.Advance(r);
        move->UpdateFacing();   // 0x1400c8d20
    }
    return true;
}

// The fields a hit writes, as a value (the shadow undoes the hit and runs the real tick).
struct Written {
    float speed;
    bool steered;
    Math::Vector3 direction;
    float heading;
    int32_t pathIndex;
};

Written Read(const CharacterComponent* self, const MoveTo* move) {
    return Written{ self->moveSpeedScale, self->steeredByMover, self->moveDirection, self->targetHeading,
                    move->pathIndex };
}

void Restore(CharacterComponent* self, MoveTo* move, const Written& w) {
    self->moveSpeedScale = w.speed;
    self->steeredByMover = w.steered;
    self->moveDirection = w.direction;
    self->targetHeading = w.heading;
    move->pathIndex = w.pathIndex;
}

// WalkHotTick: bit 0 the speed, bit 1 the facing (+0x28, +0x2C, +0x3C), bit 2 the path index,
// bit 3 the real tick did something else to the stack. Expected 0 mismatches.
long long TickDiff(const Written& hit, const Written& real) {
    long long d = 0;
    if (std::memcmp(&hit.speed, &real.speed, sizeof hit.speed) != 0) d |= 1;
    if (hit.steered != real.steered || std::memcmp(&hit.direction, &real.direction, sizeof hit.direction) != 0 ||
        std::memcmp(&hit.heading, &real.heading, sizeof hit.heading) != 0)
        d |= 2;
    if (hit.pathIndex != real.pathIndex) d |= 4;
    return d;
}

// COMPPROF=4: the sim stays the faithful one. A live record is checked, the hit it would give
// runs on the live objects and is undone, then the real executor runs.
[[gnu::noinline]] void RunStackShadow(CharacterComponent* self, const System::Time* time) {
    Verify(self);
    Record* r = g_table.Find(self);
    MoveTo* move = r != nullptr ? r->node : nullptr;
    bool hit = false;
    Written claimed{};
    if (r != nullptr) {
        const Written before = Read(self, move);
        hit = WalkHit(self, r);
        claimed = Read(self, move);
        Restore(self, move, before);
        Drop(self);   // the undo took a waypoint back
    }
    self->actionStack.Execute(time);
    if (hit) {
        const bool sameTop = LoneMoveOf(self) == move;
        const long long d = sameTop ? TickDiff(claimed, Read(self, move)) : 8;
        StressHarness_Verify("WalkHotTick", d == 0, d);
    }
    Rebuild(self);
}

}  // namespace

void Drop(const CharacterComponent* self) {
    DropIndex(self->characterIndex);
}

void DropStack(const ActionStack* stack) {
    if constexpr (kWalkHot) Drop(OwnerOf(stack));
}

bool Verify(const CharacterComponent* self) {
    if (!g_table.Live(self->characterIndex)) return true;
    const long long d = g_table.Diff(self, LoneMoveOf(self));
    StressHarness_Verify("WalkHot", d == 0, d);
    if (d != 0) Drop(self);
    return d == 0;
}

void Rebuild(const CharacterComponent* self) {
    if constexpr (!kWalkHot) return;
    MoveTo* move = LoneMoveOf(self);
    if (move == nullptr || move->pathIndex < 0) return;
    const int mapSize = GameUpdateLoop::_singleton->m_game->size;
    const Math::Vector3& at = self->modelComponent->transform.translation;
    if (Ext::WalkBatch::WorldToCell(mapSize, at.x, at.y) ==
        Ext::WalkBatch::WorldToCell(mapSize, move->destination.x, move->destination.y))
        return;
    g_table.Build(self, move);
}

void RunStack(CharacterComponent* self, const System::Time* time) {
    if constexpr (kWalkHot) {
        if (g_verifyOn) {
            RunStackShadow(self, time);
            return;
        }
        Record* r = g_table.Find(self);
        if (r != nullptr && WalkHit(self, r)) return;
    }
    self->actionStack.Execute(time);   // drops the record
    Rebuild(self);
}

}  // namespace WalkHot
