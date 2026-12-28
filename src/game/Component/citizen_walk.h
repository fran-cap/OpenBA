#pragma once
// ============================================================================
// src/game/Component/citizen_walk.h -- the windows' walks over every citizen (perf, identical answers)
// ============================================================================
// The town status, professions and town hall windows read a few fields of every citizen once per
// rendered frame. A citizen is a 0x290-byte record reached through a dense pointer array, so the walk
// is a chain of cache misses. No field is copied:
//
//  * StatusIcon(): the citizen's StatusIconComponent from the handle CitizenComponent keeps (+0x280,
//    beside `description`) instead of FindComponent, which reads the entity, its component array and
//    the vptr of every component before the match. The handle's writers: the ctor (null), Startup (the
//    same first-match find) and Persist (the saved reference of that field). A null handle asks
//    FindComponent.
//  * Prefetch<>() / PrefetchStatusIcon(): the lines the loop reads, a few citizens ahead. Hints only.
//
// COMPPROF=4 (stress_harness.cpp sets the hook, as type_cache.h): every handle is compared with the
// find ("CitizenStatusIcon", expect 0). docs/extensions/handins/CACHE_DIALOGS.md
// ============================================================================

#include <cstddef>
#include <cstdint>
#include "object/Internal.h"
#include "Component/CitizenComponent.h"
#include "Component/StatusIconComponent.h"
#include "Entity/ComponentEntity.h"

namespace CitizenWalk {

using Handle = Object::InternalPtr<CitizenComponent>;

constexpr int32_t kFieldsAhead = 8;
constexpr int32_t kIconAhead   = 4;   // its citizen's handle line was asked for four citizens earlier

inline int g_verify = 0;
inline void (*g_report)(bool ok, long long detail) = nullptr;

// The lines that hold these byte offsets of the citizen kFieldsAhead further on.
template <size_t... Offsets>
[[gnu::always_inline]] inline void Prefetch(const Handle* citizens, int32_t i, int32_t count) {
    static_assert(((Offsets < sizeof(CitizenComponent)) && ...));
    if (i + kFieldsAhead >= count) return;
    const uintptr_t record = reinterpret_cast<uintptr_t>(citizens[i + kFieldsAhead].Get());   // CAST-OK: ptr_int
    (__builtin_prefetch(reinterpret_cast<const void*>(record + Offsets)), ...);                // CAST-OK: ptr_int
}

// The icon mask of the citizen kIconAhead further on.
[[gnu::always_inline]] inline void PrefetchStatusIcon(const Handle* citizens, int32_t i, int32_t count) {
    if (i + kIconAhead >= count) return;
    const StatusIconComponent* icons = citizens[i + kIconAhead]->statusIcon.Get();
    if (icons != nullptr) __builtin_prefetch(&icons->_geometry.activeMask);
}

// citizen->_entity->FindComponent<StatusIconComponent>(), the same answer.
inline const StatusIconComponent* StatusIcon(const CitizenComponent* citizen) {
    const StatusIconComponent* icons = citizen->statusIcon.Get();
    if (icons == nullptr) return citizen->_entity->FindComponent<StatusIconComponent>();
    if (g_verify != 0) {
        const StatusIconComponent* found = citizen->_entity->FindComponent<StatusIconComponent>();
        if (g_report != nullptr) g_report(found == icons, citizen->_entity->_entityId);
        return found;
    }
    return icons;
}

}  // namespace CitizenWalk
