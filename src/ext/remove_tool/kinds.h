#pragma once
// ============================================================================
// src/ext/remove_tool/kinds.h -- ext.remove_tool's rules, standard C++ only
// ============================================================================
// NOT RETAIL. docs/extensions/handins/REMOVETOOL.md. What a tile is to the removal tool, and which of the game's
// removal tools takes it.
// ============================================================================

#include <cstddef>
#include <vector>

namespace Ext {
namespace RemoveTool {

enum class Kind { Resource, Road, Building };
constexpr int kKinds = 3;

// What the game says is on a tile.
struct Tile {
    bool building = false;   // a building, a field or a site: something the game can pull down
    bool road = false;       // built or ordered
};

// What a drag that starts here removes. A tile with neither a building nor a road is the woods: the gaps between
// trees are most of it, and it is the one kind that never takes away what the player has built.
inline Kind KindOf(const Tile& tile) {
    if (tile.building) return Kind::Building;
    return tile.road ? Kind::Road : Kind::Resource;
}

// One of the removal tools in the toolbar, as its description has it.
struct Offer {
    bool resources = false;
    size_t resourceKinds = 0;   // how many it is limited to, 0 for every one
    bool roads = false;
    bool buildings = false;
    bool other = false;         // it cancels a removal or raises a priority
};

// The offer for a kind: the one that takes that kind and nothing else, for resources every one of them (else the
// most). -1 when the game has none.
inline int PickOffer(const std::vector<Offer>& offers, Kind kind) {
    int best = -1;
    for (size_t i = 0; i < offers.size(); ++i) {
        const Offer& o = offers[i];
        const bool wanted[kKinds] = { o.resources, o.roads, o.buildings };
        const bool only = (o.resources ? 1 : 0) + (o.roads ? 1 : 0) + (o.buildings ? 1 : 0) == 1;
        if (!wanted[static_cast<int>(kind)] || !only || o.other) continue;
        if (best < 0) {
            best = static_cast<int>(i);
        } else if (kind == Kind::Resource) {
            const size_t had = offers[static_cast<size_t>(best)].resourceKinds;
            if (had != 0 && (o.resourceKinds == 0 || o.resourceKinds > had)) best = static_cast<int>(i);
        }
    }
    return best;
}

}  // namespace RemoveTool
}  // namespace Ext
