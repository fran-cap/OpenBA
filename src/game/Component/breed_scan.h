#pragma once
// ============================================================================
// src/game/Component/breed_scan.h -- "has any animal become ready to breed since I looked?"
// ============================================================================
// NOT RETAIL, the same births by proof (docs/extensions/handins/CACHE_COMPS.md).
//
// PastureComponent::Reproduce (0x140127370) walks livestock -> entity -> component array
// -> AnimalComponent for every animal of every pasture on every tick, to test one bit
// (AnimalComponent::_flags bit 21) that an animal sets once per offspring term. A pass
// over a pasture leaves the bit clear on all its animals, so the next pass has nothing to
// do until an animal gains the bit or joins the pasture.
//
// One global count goes up at each of those events; a pasture remembers the count from
// just BEFORE its last full pass and skips the walk while the count is the same.
//
// EVERY place that can hand a pasture an animal with bit 21 set must call Note():
//   bit 21 set          AnimalComponent::Update (animalcomponent.cpp), the only setter
//   an animal joins     LivestockComponent::SetPasture (pasturecomponent_states.cpp)
//   a load              AnimalComponent::Persist (animalwave_serialize.cpp) and
//                       PastureComponent::Persist (pasturecomponent.cpp)
// A forgotten call delays a birth until the next Note() by any animal; the COMPPROF=4
// shadow `BreedScan` reports it.
//
// The table is direct-mapped on the pasture's address. A pasture that loses its slot to
// another one only walks again. A new pasture at a dead one's address gets its animals
// through SetPasture or a load, and both call Note(), so an old entry cannot hide them.
// Main thread only, as the simulation is. Pure: tests/unit/breed_scan_test.cpp.
// ============================================================================
#include <cstddef>
#include <cstdint>

namespace BreedScan {

class Ledger {
public:
    void Note() { ++_count; }
    uint64_t Count() const { return _count; }

    // True when no event came after the pasture's last full pass began.
    bool NothingNew(const void* pasture) const {
        const Slot& slot = _slots[Index(pasture)];
        return slot.pasture == pasture && slot.count == _count;
    }
    // After a full pass: `countBefore` is Count() from before its first animal.
    void Passed(const void* pasture, uint64_t countBefore) {
        Slot& slot = _slots[Index(pasture)];
        slot.pasture = pasture;
        slot.count = countBefore;
    }

private:
    static constexpr size_t kSlots = 256;

    struct Slot {
        const void* pasture = nullptr;
        uint64_t count = 0;
    };
    static size_t Index(const void* pasture) {
        const uint64_t bits = reinterpret_cast<uintptr_t>(pasture) >> 3;   // CAST-OK: a hash of the address
        return static_cast<size_t>((bits * 0x9E3779B97F4A7C15ull) >> 56);
    }

    uint64_t _count = 1;
    Slot _slots[kSlots];
};

extern Ledger g_ledger;   // pasturecomponent_states.cpp

inline void Note() { g_ledger.Note(); }

}  // namespace BreedScan
