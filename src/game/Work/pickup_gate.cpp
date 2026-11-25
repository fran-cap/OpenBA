// src/game/Work/pickup_gate.cpp
// Pickup "does the town want this resource?" gate — faithful 1:1 ports of
// 0x14008d3c0 + its two helpers 0x14012d990 and 0x14012d560.
//
// 0x14008d3c0 is called from Pickup::Execute (0x1400f2f00) after the status test, the
// carry-capacity check and the citizen-cell computation; if it answers false Execute returns 1.
#include "Work/exe_bodies.h"
// It walks the town manager's storage-location list and asks, for each entry:
// "does this storage location accept this resource category, and can it physically
// take this amount?".
//
// Type-id cells (ENDGAME B.3.9 D5: read BY CELL through the class's own TypeId(),
// names recovered from their RegisterType DATA writes via Ghidra xrefs):
//   0x1401c7ee8 = StorageLocationComponent    (StorageLocationComponent_RegisterType)
//   0x1401c7f20 = StorageLocationDescription  (StorageLocationDescription_Register)
//   0x1401c7e78 = StorageComponent
//   0x1401c7cb8 = RawMaterialDescription
//
// Sub-callees (called by name): 0x140006270 Entity_FindComponent_Storage,
// 0x14012cd80 StorageComponent_impl_cd80 (CanAdd). Plus engine dispatch slots
// 0x140152a90 IBP ctor / 0x140152a98 IsDerivedFrom.
//
// Bodies are unconditional so this compiles as-is in the standalone exe.

#include "object/TypeInfo.h"
#include "Action/exe_bodies.h"      // B3R: 0x14012cd80
#include "object/Internal.h"
#include <new>
#include <cstdint>
#include "Object/factory_registration.h"
#include "Component/StorageLocationDescription.h"   // ENDGAME B.3.8 CB3: StorageLocationDescription::TypeId()
#include "Component/RawMaterialDescription.h"   // ENDGAME B.3.8 CB3: RawMaterialDescription::TypeId()
#include "Component/StorageLocationComponent.h"   // ENDGAME B.3.8 CB3: StorageLocationComponent::TypeId()
#include "Component/StorageComponent.h"   // ENDGAME B.3.8 CB3: StorageComponent::TypeId()
#include "Component/ComponentDescription.h"
#include "Component/Description.h"
#include "Entity/ComponentEntity.h"
#include "Entity/CitizenBehavior.h"
#include "Object/type_cache.h"   // PERF (TYPECACHE): the two walks' Type() through the vptr cache
#include "stress_harness.h"      // PERF (GATECUT): g_verifyOn / StressHarness_Verify, the COMPPROF=4 shadow
#include "ext/extra_flags/extra_flags.h"   // EXT SEAM ext.extra_flags_limits (NOT RETAIL)

namespace {

// B3R: slot 0x140152a90 is ??0InternalBasePtr, slot 0x140152a98 is the raw member
// Object::Base::IsDerivedFrom; 0x14012cd80 is called by name.

// ⚠️ THE TWO SEARCHES BELOW WALK DIFFERENT STRUCTURES WITH DIFFERENT LAYOUTS. They look
// interchangeable and are NOT — sharing one helper crashed twice, once per call site:
//   8d3c0 searches a ComponentEntity's COMPONENTS:      _components / _components._size
//   12d990 searches a description object's DESCRIPTIONS: _subDescs / _subDescCount
// (12d990's param_2 is the entity's ComponentDescription, not the entity — and it looks
// for RawMaterialDESCRIPTION, not a component.) Both verified in their own disassembly.

// 8d3c0's search: the ComponentEntity's components. Per-slot CheckPtr, as the original,
// and no null-slot test (0x14008d410-0x14008d42d: [slot] -> [vtbl+0x10] directly).
template <class T>
T* PG_FindComp(ComponentEntity* entity) {
    const uint32_t tid = T::TypeId();
    int count = entity->_components._size;
    for (int i = 0; i < count; ++i) {
        Component* comp = entity->_components[i].Get();
        if (TypeCache::TypeOf(comp) != tid) continue;   // PERF TYPECACHE: Type(), the same answer
        Component* c = entity->_components[i].Get();
        return c->IsDerivedFrom(tid) ? static_cast<T*>(c) : nullptr;
    }
    return nullptr;
}

// 12d990's search: the description list. Faithful to the original's shape: NO per-slot
// CheckPtr, and it BREAKS on the first type-id match (returning null when that hit fails
// IsDerivedFrom, rather than scanning on). No null-entry test (0x14012d9c0-0x14012d9d1).
RawMaterialDescription* PG_FindRawMaterialDesc(ComponentDescription* descObj) {
    const uint32_t tid = RawMaterialDescription::TypeId();
    int count = descObj->_subDescCount;
    for (int i = 0; i < count; ++i) {
        Description* d = descObj->_subDescs[i];
        if (TypeCache::TypeOf(d) != tid) continue;   // PERF TYPECACHE: Type(), the same answer
        Description* c = descObj->_subDescs[i];
        return c->IsDerivedFrom(tid) ? static_cast<RawMaterialDescription*>(c) : nullptr;
    }
    return nullptr;
}

} // namespace

// ============================================================
// StorageLocationComponent::AcceptMask (0x14012d560) — accept-mask of a storage location.
//   m = (its description +0x18, as StorageLocationDescription) +0x20
//   if (m == 0) m = (StorageComponent of its entity (+0x10)) +0x3c
// NOTE: the original dereferences the IsDerivedFrom result unguarded (+0x20) and the
// found StorageComponent unguarded (+0x3c). Kept faithful — do not add null guards
// without re-deriving why the original is safe here.
// ============================================================
int StorageLocationComponent::AcceptMask() {
    Description* obj = _description;
    // 0x1401c7f20 is StorageLocationDescription's own cell: StorageLocationDescription::TypeId().
    uint32_t tidDesc = StorageLocationDescription::TypeId();
    StorageLocationDescription* desc =
        obj->IsDerivedFrom(tidDesc) ? static_cast<StorageLocationDescription*>(obj) : nullptr;

    int mask = static_cast<int>(desc->_locationType);
    if (mask == 0) {
        // the StorageComponent finder 0x140006270
        StorageComponent* storage = _entity->FindComponent<StorageComponent>();
        mask = static_cast<int>(storage->rawMaterialFlags);
    }
    return mask;
}

// ============================================================
// Pickup_helper_d990 (0x14012d990)
//   "Does this storage location's accept-mask cover this resource's category?"
//     resCat = (RawMaterialDescription of the resource's description) + 0x5c
//     return (resCat & slComp->AcceptMask()) != 0
// It reads no field of its first argument (it hands it to 0x14012d560): a free function.
// NOTE: the original dereferences the RawMaterialDescription result unguarded (+0x5c)
// when the component is absent. Kept faithful.
// ============================================================
static uint64_t PickupGate_Accepts_12d990(StorageLocationComponent* slComp, ComponentDescription* resEntity) {

    // NOTE: description-list layout, NOT the component layout — see the warning above
    // PG_FindComp. `resEntity` here is the entity's description object.
    RawMaterialDescription* rawDesc = PG_FindRawMaterialDesc(resEntity);

    uint32_t resCat = rawDesc->_flags;
    uint32_t mask   = static_cast<uint32_t>(slComp->AcceptMask());
    if ((resCat & mask) != 0) {
        return 1u;
    }
    // EXT SEAM (NOT RETAIL, docs/extensions/handins/EXTRAFLAGSLIMITS.md): ext.extra_flags_limits (class C),
    // the side masks.
    if (!Ext::ExtraFlags::g_on) {
        return 0u;
    }
    Description* slDesc = slComp->_description;
    const StorageLocationDescription* loc =
        slDesc->IsDerivedFrom(StorageLocationDescription::TypeId())
        ? static_cast<StorageLocationDescription*>(slDesc) : nullptr;
    return Ext::ExtraFlags::LocationAccepts(rawDesc, loc, slComp) ? 1u : 0u;
}

// ============================================================
// CitizenBehavior::HasStorageFor (Pickup_helper_d3c0, 0x14008d3c0) — THE gate.
//   this     = the town manager (GameUpdateLoop::m_citizenList); its +0x00 entity list
//   resource = the resource's ComponentDescription
//   amount   = amount
// For each storage-location entity in the list: find its StorageLocationComponent and
// its StorageComponent, then require BOTH d990 (accepts this category) and
// StorageComponent_impl_cd80 (can physically take `amount`). Returns true on the first
// match, false if none — including when the list is empty. (Retail answers in AL.)
//
// Measured 2026-07-16: list0.count == 1 in standalone at game start (the Barn), so this
// loop does run; the "empty list" hypothesis was ruled out by probe, not assumed.
// No null-entry test: 0x14008d400 / 0x14008d45f read the entry and its +0x38 count directly.
// ============================================================
//
// PERF (GATECUT): the same answer for less work. Retail's body is HasStorageForRetail below; the
// game runs this one. Every read in the loop is pure (Type(), IsDerivedFrom, AcceptMask's reads,
// the description scan), and only CanAdd's answer leaves it, so:
//  * the resource's RawMaterialDescription (d990's scan of `resource`, the same object every
//    entry) is found once, at the first entry, where retail first finds it, and its category read
//    there (a null still faults on that read, at the same entry);
//  * the StorageComponent scan runs only for an entry whose mask accepts the category, the one
//    case retail reads the pointer (CanAdd); for the others retail found it and dropped it.
// Same CanAdd calls in the same order with the same arguments, the same return. Under the
// COMPPROF=4 shadow retail's body runs beside it ("StorageGate").
bool CitizenBehavior::HasStorageFor(ComponentDescription* resource, int amount) {
    if (g_verifyOn != 0) {
        const bool real = HasStorageForRetail(resource, amount);
        const bool fast = HasStorageForFast(resource, amount);
        StressHarness_Verify("StorageGate", real == fast, storageLocations._size);
        return real;
    }
    return HasStorageForFast(resource, amount);
}

bool CitizenBehavior::HasStorageForFast(ComponentDescription* resource, int amount) {
    const int count = storageLocations._size;
    Object::InternalPtr<ComponentEntity>* arr = storageLocations._data;
    uint32_t resCat = 0;
    RawMaterialDescription* rawDesc = nullptr;
    for (int i = 0; i < count; ++i) {
        ComponentEntity* ent = arr[i].Get();
        StorageLocationComponent* slComp = PG_FindComp<StorageLocationComponent>(ent);
        if (i == 0) {
            rawDesc = PG_FindRawMaterialDesc(resource);
            resCat = rawDesc->_flags;
        }
        const uint32_t mask = static_cast<uint32_t>(slComp->AcceptMask());
        if ((resCat & mask) == 0) {
            // EXT SEAM (NOT RETAIL, docs/extensions/handins/EXTRAFLAGSLIMITS.md): ext.extra_flags_limits
            // (class C), the side masks, as PickupGate_Accepts_12d990 does (this fast body must answer what
            // the retail body above answers, the seam included).
            if (!Ext::ExtraFlags::g_on) {
                continue;
            }
            Description* slDesc = slComp->_description;
            const StorageLocationDescription* loc =
                slDesc->IsDerivedFrom(StorageLocationDescription::TypeId())
                ? static_cast<StorageLocationDescription*>(slDesc) : nullptr;
            if (!Ext::ExtraFlags::LocationAccepts(rawDesc, loc, slComp)) {
                continue;
            }
        }
        StorageComponent* stComp = PG_FindComp<StorageComponent>(arr[i].Get());
        if (static_cast<char>(stComp->CanAdd(resource, amount)))   // 0x14012cd80; only AL is read
            return true;
    }
    return false;
}

// Retail's body (0x14008d3c0, line for line): the COMPPROF=4 shadow's reference.
bool CitizenBehavior::HasStorageForRetail(ComponentDescription* resource, int amount) {
    // `if (0 < (int)param_1[1])` — the list's int32 count.
    int count = storageLocations._size;
    Object::InternalPtr<ComponentEntity>* arr = storageLocations._data;

    for (int i = 0; i < count; ++i) {
        Object::InternalPtr<ComponentEntity>* slot = &arr[i];

        ComponentEntity* ent = slot->Get();
        StorageLocationComponent* slComp = PG_FindComp<StorageLocationComponent>(ent);

        // The original re-reads the list entry (and re-CheckPtrs) for the second scan.
        ent = slot->Get();
        StorageComponent* stComp = PG_FindComp<StorageComponent>(ent);

        if (PickupGate_Accepts_12d990(slComp, resource)) {
            if (static_cast<char>(stComp->CanAdd(resource, amount)))   // 0x14012cd80; only AL is read
                return true;
        }
    }
    return false;
}
