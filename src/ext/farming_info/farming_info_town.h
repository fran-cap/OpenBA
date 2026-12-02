#pragma once
// ============================================================================
// src/ext/farming_info/farming_info_town.h -- ext.farming_info: the game side (reads the town)
// ============================================================================
// NOT RETAIL. docs/extensions/handins/FARMINGINFO.md. Engine side: not in the unit build.
// ============================================================================

#include <vector>

#include "ext/farming_info/farming_info.h"

class ComponentDescription;
class ComponentEntity;

namespace Ext {
namespace FarmingInfo {

// One line of the tab: a crop, orchard tree or livestock type and what the town has of it.
struct Entry {
    const ComponentDescription* type = nullptr;
    int category = kCrop;
    // The type is in the town's available farm types (the lists the Crop, Orchard and Pasture boxes offer).
    bool owned = false;
    Tally tally;
};

// Every farm type the game knows (a template with a SelectDescription whose group is a section), in the
// game's own order, section by section, with the town's fields counted in. Empty with no running game.
std::vector<Entry> Gather();

// The fields of one type, for the go-to button; the order is the town's. Empty with no running game.
std::vector<ComponentEntity*> FieldsOf(const ComponentDescription* type, int category);

}  // namespace FarmingInfo
}  // namespace Ext
