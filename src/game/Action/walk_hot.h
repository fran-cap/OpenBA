// src/game/Action/walk_hot.h -- WALKHOT: what a walking character's tick reads of its action
// stack and its MoveTo, in one 64-byte record per character index
// [NON-RETAIL side table, IDENTICAL reads].
//
// MoveTo::Execute's walking branch reads, each through a dependent load, the stack's entry
// array, the action node (vptr, _next, _status) and four lines of the MoveTo (character /
// description / destination, pathIndex / pathCount, path[pathIndex], isFollowing /
// speedMultiplier), and writes none of them except pathIndex when a waypoint is reached. A live
// record holds those values, so on a hit neither the entry array, the node nor the MoveTo is
// touched until the next waypoint. The arithmetic, its order and every store are retail's.
//
// THE RECORD. Live means: the character's top entry is one entered MoveTo, alone in its chain,
// that moves this character, and it is walking (0 <= pathIndex < pathCount, pathCount >= 2), and
// no writer of any of that ran since the record was built. The live flags are a bitmap beside
// the records: Drop and a miss never touch a record's line.
//
// THE SYNC RULES: writers DROP, they do not write through. The next tick then takes the full
// path (ActionStack::Execute) and builds the record again from the live fields. The one
// exception is the waypoint advance, a live store followed by Advance(), which reads the next
// waypoint back. The character and the stack's `current`, both on lines the tick reads anyway,
// are compared on every lookup.
//
// THE WRITERS (proved by making each field const and compiling, 2027-01-02). Each one drops:
//   the stack (entry, `current`, _status, _next)
//     ActionStackPush, ActionStackWalkClear, ~ActionStack       Action/action_pf_ctors.cpp
//     ActionStack::Clear                                        Work/work_base_reimpl.cpp
//     ActionStack::Execute (precheck, pop; and through it every store of MoveTo::Execute)
//                                                               Component/citizenai_executor.cpp
//     WAC_AppendInline / WCP_AppendInline (inlined pushes)      Work/work_act_clear.cpp, work_act_consume.cpp
//     WorkAct_HuntWorkCtor_bbbc0's chain link (_next)           Work/work_act_hunt.cpp
//     ActionStack_AbortForEntity_c52c0                          Component/destroycomponent_state6.cpp
//     CharacterComponent::Startup, ::Persist                    Component/charactercomponent*.cpp
//     Action::Persist (_status, load only: every record)        Action/action.cpp
//   the MoveTo
//     MoveTo::Persist (load only: every record), ::Enter        Action/moveto.cpp
//     MoveTo::PathSetup                                         Action/action_base_move.cpp
//     PathfinderThread::TakePath (path): called from MoveTo::Execute only, under ActionStack::Execute
//     the constructors: the object is on no stack yet
//     ext.walk_batch's step (Advance) and its shadow's undo     ext/walk_batch/walk_batch.cpp
//   the character index
//     CharacterGrid::Register, ::Release, ~CharacterGrid        Component/charmanager.cpp
//     CharacterComponent::Startup, ::OnAdded, ::OnRemove, ::Persist (each through the two above)
// A NEW WRITER of one of those fields must call Drop. Nothing here depends on the map: the
// record holds no cell but the waypoint's, which is the MoveTo's own.
//
// COMPPROF=4 checks every live record against the live objects and runs each hit beside the
// real tick (shadows WalkHot and WalkHotTick, walk_hot.cpp). Main thread only, as the tick is.
// The table is templated on the game types so tests/unit/walk_hot_test.cpp runs the same code
// over plain structs.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

class CharacterComponent;
class CharacterDescription;
class MoveTo;
struct ActionStack;
namespace System { class Time; }

namespace WalkHot {

// The kill switch: false = every tick takes the full path, no record is built.
static constexpr bool kWalkHot = true;

template <class C, class M, class D>
struct alignas(64) RecordOf {
    const C* who;            // the character the record is for
    M* node;                 // its MoveTo: the waypoint advance stores pathIndex there
    const D* description;    // MoveTo +0x30
    float destX, destY;      // +0x38, +0x3C
    int32_t waypoint;        // path[pathIndex] (+0x68 + 4 * (+0x60))
    float speedMultiplier;   // +0x478
    int32_t current;         // ActionStack +0x18
    bool isFollowing;        // +0x474
};

// The MoveTo of a character whose top entry is one entered MoveTo, alone, that moves this
// character; else null. `isMoveTo` names the node's class from its vptr.
template <class M, class C, class IsMoveTo>
M* LoneMove(const C* self, IsMoveTo&& isMoveTo) {
    const int32_t current = self->actionStack.current;
    if (current < 0) return nullptr;
    auto* top = self->actionStack.actions[current].Get();
    if (top == nullptr || !isMoveTo(top)) return nullptr;
    M* move = static_cast<M*>(top);
    if (!move->_status || move->_next.Get() != nullptr || move->character.Get() != self) return nullptr;
    return move;
}

template <class C, class M, class D>
class TableOf {
public:
    using Record = RecordOf<C, M, D>;

    bool Live(int32_t index) const {
        const uint32_t i = static_cast<uint32_t>(index);   // -1 (not registered) is past the end
        return i < _count && ((_live[i >> 6] >> (i & 63)) & 1) != 0;
    }
    // The record's address, for a prefetch of a live one.
    const Record* At(int32_t index) const { return &_records[static_cast<size_t>(index)]; }

    // The character's live record, or null: take the full path.
    Record* Find(const C* self) {
        const int32_t index = self->characterIndex;
        if (!Live(index)) return nullptr;
        Record& r = _records[static_cast<size_t>(index)];
        if (r.who != self || r.current != self->actionStack.current) return nullptr;
        return &r;
    }

    void Drop(int32_t index) {
        const uint32_t i = static_cast<uint32_t>(index);
        if (i < _count) _live[i >> 6] &= ~(uint64_t{1} << (i & 63));
    }
    void DropAll() {
        for (uint64_t& word : _live) word = 0;
    }

    // `move` is LoneMove(self). Builds the record when the MoveTo is walking.
    void Build(const C* self, M* move) {
        const int32_t index = self->characterIndex;
        const int32_t at = move->pathIndex;
        if (index < 0 || at < 0 || move->pathCount < 2 || at >= move->pathCount) return;
        const size_t i = static_cast<size_t>(index);
        if (i >= _count) {
            const size_t count = (i + 256) & ~size_t{63};
            _records.resize(count);
            _live.resize(count >> 6, 0);
            _count = static_cast<uint32_t>(count);
        }
        Record& r = _records[i];
        r.who = self;
        r.node = move;
        r.description = move->description;
        r.destX = move->destination.x;
        r.destY = move->destination.y;
        r.waypoint = move->path[at];
        r.speedMultiplier = move->speedMultiplier;
        r.current = self->actionStack.current;
        r.isFollowing = move->isFollowing;
        _live[i >> 6] |= uint64_t{1} << (i & 63);
    }

    // After the live store of a reached waypoint's pathIndex + 1.
    void Advance(Record* r) {
        const int32_t at = r->node->pathIndex;
        if (at >= r->node->pathCount) {
            Drop(r->who->characterIndex);   // the path is done: Execute's stop, on the full path
            return;
        }
        r->waypoint = r->node->path[at];
    }

    // COMPPROF=4: what a live record claims against the live objects (`move` = LoneMove(self)).
    // 0 = every claim holds. bit 0 the character, bit 1 `current`, bit 2 no lone entered MoveTo,
    // bit 3 another node, bit 4 the description, bit 5 the destination, bit 6 not walking,
    // bit 7 the waypoint, bit 8 the speed, bit 9 the follow flag. Reads the node only after the
    // live stack has named it.
    long long Diff(const C* self, const M* move) const {
        const Record& r = _records[static_cast<size_t>(self->characterIndex)];
        long long d = 0;
        if (r.who != self) d |= 1;
        if (r.current != self->actionStack.current) d |= 2;
        if (move == nullptr) return d | 4;
        if (r.node != move) d |= 8;
        if (r.description != move->description) d |= 16;
        if (!SameBits(r.destX, move->destination.x) || !SameBits(r.destY, move->destination.y)) d |= 32;
        const int32_t at = move->pathIndex;
        if (at < 0 || move->pathCount < 2 || at >= move->pathCount) return d | 64;
        if (r.waypoint != move->path[at]) d |= 128;
        if (!SameBits(r.speedMultiplier, move->speedMultiplier)) d |= 256;
        if (r.isFollowing != move->isFollowing) d |= 512;
        return d;
    }

private:
    static bool SameBits(float a, float b) { return std::memcmp(&a, &b, sizeof a) == 0; }

    std::vector<Record> _records;    // per character index
    std::vector<uint64_t> _live;     // one bit per record
    uint32_t _count = 0;             // _records.size(), a multiple of 64
};

using Record = RecordOf<CharacterComponent, MoveTo, CharacterDescription>;
using Table = TableOf<CharacterComponent, MoveTo, CharacterDescription>;
static_assert(sizeof(Record) == 64, "one record, one cache line");

extern Table g_table;

// ---- the writers' side ------------------------------------------------------------------
void Drop(const CharacterComponent* self);     // its index may be -1
void DropStack(const ActionStack* stack);      // the stack is CharacterComponent::actionStack
inline void DropIndex(int32_t index) {
    if constexpr (kWalkHot) g_table.Drop(index);
}
inline void DropAll() {
    if constexpr (kWalkHot) g_table.DropAll();
}

// ---- the readers' side ------------------------------------------------------------------
// The move tick's head (0x1401094c0): ActionStack::Execute on a non-empty stack, or on a hit
// the walking branch of the one MoveTo it would run.
void RunStack(CharacterComponent* self, const System::Time* time);
// Builds the record of a walker whose full tick just ran (none when it stands in its
// destination cell: that branch reads the MoveTo every tick).
void Rebuild(const CharacterComponent* self);
// COMPPROF=4: checks a live record of this character (shadow WalkHot). False = it was wrong,
// and is dropped.
bool Verify(const CharacterComponent* self);

// The staged walk prefetch (entitylist.cpp): true when the character's tick reads its record
// instead of the stack's entries and the MoveTo.
template <class C>
[[gnu::always_inline]] inline bool PrefetchRecord(const C* character) {
    if constexpr (!kWalkHot) return false;
    if (!g_table.Live(character->characterIndex)) return false;
    __builtin_prefetch(g_table.At(character->characterIndex));
    return true;
}

}  // namespace WalkHot
