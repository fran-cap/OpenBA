// src/game/Component/sm_park.h -- SMPARK: the update walk does not visit an entity whose only
// slot-8 component is a state machine at rest.
//
// [NON-RETAIL side table, IDENTICAL ticks] docs/extensions/handins/TICKLIST2.md section 2. A slot-8
// tick of a StateMachineComponent whose state word equals its SMMEMO memo writes nothing
// (Component/sm_memo.h). When such a machine is the entity's only slot-8 component, the walk clears the
// entity's bit in its awake bitset (Entity/entitylist.cpp) and passes over it until the bit is set again.
//
// SYNC. A parked machine has pendingState < 0. Its word can then change only after a store of a
// pendingState >= 0 (the transition phase of StateMachine::Tick and of DestroyComponent's SM_RunPhase is
// entered on nothing else), and every such store is followed by NoteSmRequest:
//   ControllerLive::RequestStateTransition   controller_state_table.h (every ported handler)
//   OrchardRequestState                      orchardcomponent_states.cpp
//   ForceSMState                             firecomponent_smstate.cpp
//   DestroyComponent::RunStateMachine        keystone_a_removalcalcpath.cpp
//   ResourceProduceComponent::RequestProduce work_leaf_hunt.cpp
//   the start town's two stamps              starttown.cpp
//   the finish-builds harness                finish_builds_harness.cpp
// A new writer of StateMachine::pendingState calls it too. Startup, Persist, RelinkAndResume and the
// ctor write the bytes of a machine whose entity is not in the update tree yet.
// Everything else that could end the park (a component flag, the entity's word, a removal) reaches
// EntityList_TickListInvalidate, which sets the bit.
// SHADOW (BANISHED_STRESS_COMPPROF=4): the walk visits parked entities too. "TickList" reports one whose
// machine would not have skipped (a missed writer), "SmTickNoop" checks the skipped tick itself.
#pragma once
#include <cstdint>
#include "Component/StateMachineComponent.h"
#include "Component/sm_memo.h"

// The machine's four state bytes as SMMEMO's state word.
inline uint32_t SmStateWord(const StateMachine& m) {
    return SmMemo::StateWord(m.currentInput, m.activeState, m.pendingState, m.transitionState);
}

// This machine's next slot-8 tick is an SMMEMO skip: the test StateMachineComponent::Tick makes.
inline bool SmTickWouldSkip(const StateMachine& m) {
    return SmMemo::kEnabled && SmMemo::Hit(SmStateWord(m), m.tickMemo);
}

// After a store of pendingState: the machine's entity is awake again (statemachinecomponent.cpp).
void NoteSmRequest(const StateMachine* machine);
