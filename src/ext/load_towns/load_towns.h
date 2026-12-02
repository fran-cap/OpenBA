#pragma once
// ============================================================================
// src/ext/load_towns/load_towns.h -- ext.load_towns: the pure rules (no engine types)
// ============================================================================
// NOT RETAIL. docs/extensions/handins/LOADTOWNS.md. The Load screen gets a town list on its left;
// choosing a town shows only the saves with that town's name (the save's description text).
// These rules work on a group number per save (saves with an equal description share a number,
// worked out by the caller), so they need no engine types.
// ============================================================================

#include <cstddef>
#include <vector>

namespace Ext {
namespace LoadTowns {

constexpr int kAllTowns = -1;   // the filter value that shows every save

struct Town {
    int group = 0;      // the group number the saves of this town share
    int count = 0;      // how many saves it has
    int firstSave = 0;  // the save index of its first (newest: the list is newest first) save
};

// The towns in order of first appearance. `groupOf[i]` is save i's group number (>= 0), or -1 for
// a row that is not a real save (left out).
inline std::vector<Town> BuildTowns(const std::vector<int>& groupOf) {
    std::vector<Town> towns;
    for (size_t i = 0; i < groupOf.size(); ++i) {
        const int g = groupOf[i];
        if (g < 0) continue;
        bool found = false;
        for (Town& t : towns) {
            if (t.group == g) {
                ++t.count;
                found = true;
                break;
            }
        }
        if (!found) {
            Town t;
            t.group = g;
            t.count = 1;
            t.firstSave = static_cast<int>(i);
            towns.push_back(t);
        }
    }
    return towns;
}

// The save indexes to show, in list order: every real save for kAllTowns, else those of the group.
inline std::vector<int> VisibleSaves(const std::vector<int>& groupOf, int filter) {
    std::vector<int> out;
    for (size_t i = 0; i < groupOf.size(); ++i) {
        if (groupOf[i] < 0) continue;
        if (filter == kAllTowns || groupOf[i] == filter) out.push_back(static_cast<int>(i));
    }
    return out;
}

// The filter to use: `want` when some save has that group (or it is kAllTowns), else the newest town's group
// (the first real save's), else kAllTowns.
inline int ResolveFilter(const std::vector<int>& groupOf, int want) {
    if (want == kAllTowns) return kAllTowns;
    for (const int g : groupOf) {
        if (g == want && g >= 0) return want;
    }
    for (const int g : groupOf) {
        if (g >= 0) return g;
    }
    return kAllTowns;
}

// The selected save to keep: `selected` when it is in `visible`, else the first visible one, else -1.
inline int KeepSelection(const std::vector<int>& visible, int selected) {
    for (const int v : visible) {
        if (v == selected) return selected;
    }
    return visible.empty() ? -1 : visible.front();
}

}  // namespace LoadTowns
}  // namespace Ext
