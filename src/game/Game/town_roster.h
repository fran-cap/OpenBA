// src/game/Game/town_roster.h -- [NON-RETAIL data structure, IDENTICAL answers]
// The town's citizen list (CitizenBehavior::citizens) and residence list, one byte of flags per
// entry, for the scans that walk a whole list of 0x290-byte citizens to answer a yes/no question.
// docs/extensions/handins/CACHE_CITIZENS.md
//
// Sync rules (a stale byte is the whole risk):
//   * The bytes are made from the live lists on the first question after Invalidate(), or when
//     the list is another one or its length is not the one the bytes were kept for. Until then
//     every Note is a no-op, so world build and load need no hook of their own.
//   * NoteCitizen after a store to CitizenComponent::home, ::school, ::spouse, ::disease or
//     ::description, or to ::age where the store does not come from Update (Update's own store
//     calls NoteAge).
//   * CitizenAdded after an append to `citizens`, CitizenLeaving before a Remove from it; the
//     same pair for `residences`.
//   * NoteResidence after a store to a Family's `_size`; Invalidate after a change of
//     ResidenceComponent::residentSlots._size and after the load of the lists.
//   * ResidencesReordered after `residences` is put in another order with its length kept: the
//     bytes are kept by list position, and the length test cannot see a reorder. The employ
//     cascade's house shuffle (0x1400896a0) is the one such writer.
//   * BANISHED_STRESS_COMPPROF=4 runs retail's walks beside the answers: shadows `HomePrescan`,
//     `HomeScan`, `SpouseScan`, `BirthCount` and `AnySick`, expect 0 mismatches.
#pragma once
#include <cstdint>
#include "Game/town_roster_core.h"

class CitizenBehavior;
class CitizenComponent;
class ComponentEntity;

namespace TownRoster {

void Invalidate();

void NoteCitizen(const CitizenComponent* citizen);
void CitizenAdded(CitizenComponent* citizen);
void CitizenLeaving(CitizenComponent* citizen);

void NoteResidence(ComponentEntity* residence);
void ResidenceAdded(ComponentEntity* residence);
void ResidenceLeaving(ComponentEntity* residence);
void ResidencesReordered();

extern float g_marriageAge;   // the age kMarriageable is kept for; NaN until FindSpouse first asks

// The aging step of CitizenComponent::Update, after its store: a citizen that came of age, or to
// the marriage age.
inline void NoteAge(const CitizenComponent* citizen, float adultAge, float oldAge, float newAge) {
    if (AgeStepNoted(adultAge, g_marriageAge, oldAge, newAge)) NoteCitizen(citizen);
}

// How many citizens of the list have `flag`, every byte up to date.
int CountCitizens(const CitizenBehavior* town, CitizenFlag flag);

// The first citizen at or after list index `from` with no spouse; the list's length when none.
int NextUnmarried(const CitizenBehavior* town, int from);

// The same for an unmarried citizen older than `marriageAge`. It may also name younger ones (when
// two descriptions disagree on the age), so the caller tests the live record; it leaves none out.
int NextMarriageable(const CitizenBehavior* town, int from, float marriageAge);

// The first residence at or after list index `from` that retail's house scan would stop at: one
// with a free household slot (or with no ResidenceComponent, which faults there as in retail),
// and fewer than two slots unless `anyHousehold`. The list's length when there is none.
int NextOpenResidence(const CitizenBehavior* town, int from, bool anyHousehold);

}  // namespace TownRoster
