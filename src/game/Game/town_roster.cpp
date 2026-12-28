// src/game/Game/town_roster.cpp -- see town_roster.h.
#include "Game/town_roster.h"
#include "Component/CitizenComponent.h"
#include "Component/CitizenDescription.h"
#include "Component/ResidenceComponent.h"
#include "Entity/CitizenBehavior.h"
#include "Entity/ComponentEntity.h"
#include "Game/GameUpdateLoop.h"

namespace TownRoster {
namespace {

using CitizenPtr   = Object::InternalPtr<CitizenComponent>;
using ResidencePtr = Object::InternalPtr<ComponentEntity>;

FlagList<CitizenIbpList<CitizenComponent>, CitizenPtr>  s_citizens;
FlagList<CitizenIbpList<ComponentEntity>, ResidencePtr> s_residences;

CitizenBehavior* Town() {
    GameUpdateLoop* world = GameUpdateLoop::_singleton;
    return world != nullptr ? world->m_citizenList : nullptr;
}

uint8_t FlagsOfCitizen(const CitizenPtr& ref) {
    const CitizenComponent* c = ref.Get();
    auto homeSlots = [c]() -> int {
        const ResidenceComponent* store = c->home->FindComponent<ResidenceComponent>();
        return store != nullptr ? store->residentSlots._size : kNoResidenceComponent;
    };
    return AdultFlags(c->age, c->description->adultAge, c->school != nullptr, c->home != nullptr, homeSlots);
}

uint8_t FlagsOfResidence(const ResidencePtr& ref) {
    const ResidenceComponent* store = ref->FindComponent<ResidenceComponent>();
    if (store == nullptr) return kOpenSingle | kOpenShared;   // the scan visits it, and faults as retail does
    const int slots = store->residentSlots._size;
    bool anyFree = false;
    for (int i = 0; i < slots; ++i) {
        if (store->residentSlots[i]._size < 1) {
            anyFree = true;
            break;
        }
    }
    return OpenFlag(slots, anyFree);
}

}  // namespace

void Invalidate() {
    s_citizens.Invalidate();
    s_residences.Invalidate();
}

void NoteCitizen(const CitizenComponent* citizen) {
    const CitizenBehavior* town = Town();
    if (town == nullptr) return;
    const CitizenPtr ref(const_cast<CitizenComponent*>(citizen));
    s_citizens.Note(town->citizens, ref, FlagsOfCitizen);
}

void CitizenAdded(CitizenComponent* citizen) {
    s_citizens.Added(Town()->citizens, CitizenPtr(citizen), FlagsOfCitizen);
}

void CitizenLeaving(CitizenComponent* citizen) {
    s_citizens.Leaving(Town()->citizens, CitizenPtr(citizen));
}

void NoteResidence(ComponentEntity* residence) {
    const CitizenBehavior* town = Town();
    if (town == nullptr) return;
    s_residences.Note(town->residences, ResidencePtr(residence), FlagsOfResidence);
}

void ResidenceAdded(ComponentEntity* residence) {
    s_residences.Added(Town()->residences, ResidencePtr(residence), FlagsOfResidence);
}

void ResidenceLeaving(ComponentEntity* residence) {
    s_residences.Leaving(Town()->residences, ResidencePtr(residence));
}

int CountCitizens(const CitizenBehavior* town, CitizenFlag flag) {
    s_citizens.Sync(town->citizens, FlagsOfCitizen);
    return s_citizens.Count(flag);
}

int NextOpenResidence(const CitizenBehavior* town, int from, bool anyHousehold) {
    s_residences.Sync(town->residences, FlagsOfResidence);
    const uint8_t mask = anyHousehold ? kOpenSingle | kOpenShared : kOpenSingle;
    return s_residences.Next(from, mask);
}

}  // namespace TownRoster
