#pragma once
// ============================================================================
// src/ext/town_look.h -- when the list of the town's sites is read anew (town_sites.cpp)
// ============================================================================
// NOT RETAIL. docs/extensions/handins/SITEHIGHLIGHT.md. Standard C++, no engine. Reading the list looks at every
// building of the town. A new site or one that is gone changes a count and shows in the same frame. What changes no
// count (a finished building that is to be pulled down) shows a quarter of a second later at most.
// ============================================================================

#include <cstdint>

namespace Ext {

constexpr int64_t kLookAgainMs = 250;

// What the list was read from, and when.
struct TownLook {
    const void* town = nullptr;   // compared only
    uint32_t epoch = 0;           // moves with a new game and a load
    int buildings = 0;
    int builders = 0;             // on the builders' list, where the bridges are
    int64_t time = 0;             // milliseconds
};

inline bool LookAgain(const TownLook& last, const TownLook& now) {
    return last.town != now.town || last.epoch != now.epoch || last.buildings != now.buildings ||
           last.builders != now.builders || now.time - last.time >= kLookAgainMs;
}

}  // namespace Ext
