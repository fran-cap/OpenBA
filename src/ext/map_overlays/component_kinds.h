#pragma once
// ============================================================================
// src/ext/map_overlays/component_kinds.h -- ext.map_overlays: which components a template's entities carry
// ============================================================================
// NOT RETAIL. docs/extensions/handins/CACHE_EXTSCAN.md. Standard C++ only: unit tested
// (tests/unit/ext_component_kinds_test.cpp).
//
// The instant views walk every entity of the town for the few that carry a wanted component, and most
// entities are trees. An entity's components follow from its template:
//   * made new (ComponentEntity's ctor 0x1400c3720), it gets one component per sub-description with a
//     non-zero component type, in their order (fewer when a type has no factory);
//   * loaded (ComponentEntity::Persist 0x1400c3140), every such type missing from the save is put in at its
//     place, and a saved component the template no longer names stays behind them.
// No other code changes an entity's component list. So an entity with exactly as many components as its
// template has such types carries exactly those types, and the template alone says whether it is wanted. Any
// other count (an old save of a changed mod) and the components are read.
// ============================================================================
#include <cstdint>

namespace Ext {
namespace MapOverlays {

struct TemplateKinds {
    int32_t components = 0;   // sub-descriptions with a component type
    uint32_t kinds = 0;       // a bit per wanted type among them
};

// Bit k for each k with wanted[k] == type.
template <int N>
uint32_t KindBits(uint32_t type, const uint32_t (&wanted)[N]) {
    uint32_t bits = 0;
    for (int k = 0; k < N; ++k) {
        bits |= static_cast<uint32_t>(type == wanted[k]) << k;
    }
    return bits;
}

// `typeAt(i)`: the component type of sub-description i, 0 for none.
template <int N, class TypeAt>
TemplateKinds KindsOfTemplate(int32_t subDescriptions, TypeAt&& typeAt, const uint32_t (&wanted)[N]) {
    TemplateKinds t;
    for (int32_t i = 0; i < subDescriptions; ++i) {
        const uint32_t type = typeAt(i);
        if (type == 0) continue;
        ++t.components;
        t.kinds |= KindBits(type, wanted);
    }
    return t;
}

// The kinds of `wanted` (a mask) an entity with `components` components may carry: none = nothing to read.
inline uint32_t PossibleKinds(const TemplateKinds& t, int32_t components, uint32_t wanted) {
    return components == t.components ? t.kinds & wanted : wanted;
}

}  // namespace MapOverlays
}  // namespace Ext
