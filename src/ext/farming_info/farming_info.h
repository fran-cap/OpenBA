#pragma once
// ============================================================================
// src/ext/farming_info/farming_info.h -- ext.farming_info: the pure rules (no engine types)
// ============================================================================
// NOT RETAIL. docs/extensions/handins/FARMINGINFO.md. A Farming tab in the Town Hall window: every crop,
// orchard tree and livestock the game knows, in three sections, with whether the town owns it (the seed or
// animal is available), how many fields hold it and the tiles they cover (for pastures, the animals).
// These rules need no engine types: the counting step, the section header text, the number format and the
// go-to-next cycle.
// ============================================================================

#include <cstdint>
#include <string>

namespace Ext {
namespace FarmingInfo {

// The sections, in the order the tab shows them. The values are the game's own SelectDescription groups
// (CropUI::GetCategory 0, OrchardUI 1, PastureUI 2).
enum Category : int { kCrop = 0, kOrchard = 1, kPasture = 2, kCategoryCount = 3 };

inline bool ValidCategory(int c) { return c >= 0 && c < kCategoryCount; }

// What the fields holding one type add up to.
struct Tally {
    int inUse = 0;    // fields (crop fields, orchards, pastures) set to this type
    // The squares those fields take up (crop: grid cells; orchard and pasture: the plot, width x height).
    int area = 0;
    // What stands on them: the plants of a crop field, the trees of an orchard, the animals of a pasture.
    int items = 0;
};

// One field of a type. A negative count (a field not set up yet) adds nothing to the sums, but the field
// counts.
inline void AddField(Tally& t, int tiles, int items) {
    ++t.inUse;
    if (tiles > 0) t.area += tiles;
    if (items > 0) t.items += items;
}

// "1,680": digits grouped by thousands with a comma.
inline std::string Grouped(int v) {
    std::string digits = std::to_string(v < 0 ? -static_cast<long long>(v) : static_cast<long long>(v));
    std::string out;
    int n = 0;
    for (size_t i = digits.size(); i > 0; --i) {
        if (n > 0 && n % 3 == 0) out.insert(out.begin(), ',');
        out.insert(out.begin(), digits[i - 1]);
        ++n;
    }
    return v < 0 ? "-" + out : out;
}

// The count in a section header: "8 of 8 owned".
inline std::string OwnedLine(int owned, int total) {
    return std::to_string(owned) + " of " + std::to_string(total) + " owned";
}

// The next field to visit: the index after `last` among `count` fields, wrapping; 0 when `last` is not a
// valid index (nothing visited yet); -1 when there are no fields.
inline int NextField(int last, int count) {
    if (count <= 0) return -1;
    if (last < 0 || last >= count - 1) return 0;
    return last + 1;
}

}  // namespace FarmingInfo
}  // namespace Ext
