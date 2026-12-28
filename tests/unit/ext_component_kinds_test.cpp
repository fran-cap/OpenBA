// ============================================================================
// tests/unit/ext_component_kinds_test.cpp -- CACHE_EXTSCAN: a template's component kinds
// ============================================================================
// src/ext/map_overlays/component_kinds.h against the entity's own component list, over transcriptions of the
// two bodies that make one: ComponentEntity's ctor (0x1400c3720) and the load leg of its Persist
// (0x1400c3140). docs/extensions/handins/CACHE_EXTSCAN.md
// ============================================================================
#include "unit.h"
#include "ext/map_overlays/component_kinds.h"

#include <cstdint>
#include <random>
#include <vector>

namespace {

using namespace Ext::MapOverlays;
using Types = std::vector<uint32_t>;

constexpr uint32_t kWanted[4] = {11, 12, 13, 14};
constexpr uint32_t kNoFactory = 9;

// The ctor: a component per sub-description with a type, less the types nothing can make.
Types Construct(const Types& subs) {
    Types comps;
    for (const uint32_t type : subs) {
        if (type != 0 && type != kNoFactory) comps.push_back(type);
    }
    return comps;
}

// Persist's load: the saved components, each of the template's types that is not at its place put in there.
Types Load(const Types& saved, const Types& subs) {
    Types comps = saved;
    size_t at = 0;
    for (const uint32_t type : subs) {
        if (type == 0) continue;
        if (at < comps.size() && comps[at] == type) {
            ++at;
            continue;
        }
        comps.insert(comps.begin() + static_cast<std::ptrdiff_t>(at), type);
        ++at;
    }
    return comps;
}

uint32_t Carried(const Types& comps) {
    uint32_t bits = 0;
    for (const uint32_t type : comps) bits |= KindBits(type, kWanted);
    return bits;
}

// Nothing carried and wanted may be missing from the answer; and with the template's own count of
// components the answer is exact.
bool Right(const Types& comps, const Types& subs, bool& exact) {
    const TemplateKinds t =
        KindsOfTemplate(static_cast<int32_t>(subs.size()), [&](int32_t i) { return subs[static_cast<size_t>(i)]; },
                        kWanted);
    for (uint32_t wanted = 0; wanted < 16; ++wanted) {
        const uint32_t possible = PossibleKinds(t, static_cast<int32_t>(comps.size()), wanted);
        if ((Carried(comps) & wanted & ~possible) != 0) return false;
        exact = static_cast<int32_t>(comps.size()) == t.components;
        if (exact && possible != (Carried(comps) & wanted)) return false;
    }
    return true;
}

}  // namespace

UNIT_TEST(component_kinds_of_every_small_template) {
    // Every template of three sub-descriptions over seven types, made new and loaded from every saved list of
    // up to three components.
    const uint32_t types[7] = {0, 1, 11, 12, 13, 2, kNoFactory};
    int wrong = 0;
    int answered = 0;
    for (int code = 0; code < 7 * 7 * 7; ++code) {
        const Types subs = {types[code % 7], types[code / 7 % 7], types[code / 49]};
        bool exact = false;
        if (!Right(Construct(subs), subs, exact)) ++wrong;
        if (exact) ++answered;
        for (int old = 0; old < 7 * 7 * 7; ++old) {
            Types saved;
            for (const uint32_t type : {types[old % 7], types[old / 7 % 7], types[old / 49]}) {
                if (type != 0) saved.push_back(type);
            }
            if (!Right(Load(saved, subs), subs, exact)) ++wrong;
        }
    }
    CHECK_EQ(wrong, 0);
    CHECK_EQ(answered, 6 * 6 * 6);   // all but those with a type nothing can make
}

UNIT_TEST(component_kinds_of_random_templates) {
    std::mt19937 rng(20);
    int wrong = 0;
    int answered = 0;
    for (int n = 0; n < 20000; ++n) {
        Types subs(rng() % 12);
        for (uint32_t& t : subs) t = rng() % 16;
        Types saved = Construct(subs);
        if (rng() % 2 == 0 && !saved.empty()) saved.erase(saved.begin() + static_cast<std::ptrdiff_t>(rng() % saved.size()));
        if (rng() % 2 == 0) {
            saved.insert(saved.begin() + static_cast<std::ptrdiff_t>(rng() % (saved.size() + 1)), 1 + rng() % 15);
        }
        bool exact = false;
        if (!Right(Load(saved, subs), subs, exact)) ++wrong;
        if (exact) ++answered;
    }
    CHECK_EQ(wrong, 0);
    CHECK(answered > 1000);
}
