#pragma once
// ============================================================================
// src/ext/extra_limits/extra_limits.h -- ext.extra_flags_limits, the limits half
// (class C, default OFF; see CLASS C)
// NOT RETAIL. docs/extensions/handins/EXTRAFLAGSLIMITS.md. Retail's town ledger
// (CitizenBehavior::professionResources) has 21 ResourceLimit categories: 11 named ones and Custom0..9. A mod
// that needs another category -- a "Fruit" limit apart from "Food" -- has no slot left. This extension gives
// the ledger 21 more, Custom10..30 (ledger indices 21..41).
//
// WHERE THE CATEGORIES COME FROM. A mod compiled with bacc's `/extraflags` names them in its own
// objects (see object_entries.h):
//   - a good counts in the category of its CustomN side flag (ext.extra_flags carries the flag);
//   - a recipe's own `_resourceLimit` (`_products[N]._resourceLimit`) names the category that the
//     recipe stops at;
//   - a crop field, forester, hunter, fishing dock, herbalist, livestock pen or orchard names the category it
//     stops at the same way;
//   - a merchant's `_sellFlags`, `_wantFlags` and `_buyFlags` and a market's `_fillType` entries take side
//     flags. The author writes each such field twice (the vanilla value, then the OpenBA value); the retail
//     compiler keeps the first.
//
// WHAT IT DOES. While the row is active for the game: (1) the ledger holds 42 entries; (2) the stock of each
// good that carries a side flag is added to that category's `currentCount` on the town's count cycle, besides
// the retail category it already counts in; (3) a recipe or building that names a category gets it as its
// `materialType` (or limit field), so the retail production gate (stock >= limit stops the job) works on it;
// (4) the player sets each category's limit in the game's own Limits window (the mod's UI rows). Retail's own
// 21 categories, the status bar and the Town Hall are untouched.
//
// CLASS C. The ledger rides in a retail class's Serialize, so it is never grown there: the save writes
// retail's 21 entries, and the 21 limits go in the row's record in the save tail (save_state.cpp, wire v1, by
// category NAME). The counts are recomputed by the first count cycle after a load. With the row off, retail's
// ledger and Serialize are byte for byte unchanged (the resave gate).
//
// SELECTION (DESIGN.md hook rules 3 and 4): runtime.cpp's BeginFrame reads the row once per frame, and the
// seams test g_ready first.
//
// Standard C++ only here: tests/unit/ext_extra_limits_test.cpp links extra_limits.cpp and save_state.cpp on
// their own. The game glue (the lookup of loaded resources, the ledger, the recipe patch) is runtime.cpp,
// which is part of the exe only.
#include <cstdint>
#include <string>
#include <vector>

namespace Object {
    class External;
    class Base;
}
class RawMaterialDescription;
struct TradeMerchant;
class MarketDescription;
namespace UI {
    class Element;
    class DialogController;
    class DialogInstance;
}

namespace Ext { namespace SaveTail {
    struct StateCodec;
} }

namespace Ext {
namespace ExtraLimits {

constexpr int kCategories = 21;          // Custom10..30
constexpr int kFirstName = 10;           // Custom10 is the first (retail has Custom0..9)
constexpr int kFirstRealOrdinal = 11;    // the ledger index of Custom0 (Custom0..9 are retail's, 11..20)
constexpr int kFirstOrdinal = 21;        // the ledger index of Custom10 (retail has 0..20)
static_assert(kFirstRealOrdinal + 10 == kFirstOrdinal,
    "Custom0..9 are the ten ledger entries before Custom10");
constexpr int kLedgerSize = kFirstOrdinal + kCategories;   // 42
constexpr int32_t kDefaultLimit = 1000;  // as retail's Custom0..9
constexpr int32_t kMaxLimit = 999999;    // the retail Limits window's spinner ceiling

// "Custom16" -> 6 (the zero-based category); -1 for any other text. Case-sensitive, as the hook's names were.
int CategoryFromName(const std::string& name);
// A limit's name as the town ledger row it gates on: retail's own names (Log, Stone, Iron, Fuel, Tools, Food,
// Herbs, Clothing, Alcohol, Coal, Textile: rows 0..10), Custom0..9 (rows 11..20, retail's) and Custom10..30
// (rows 21..41, the extension's).
// -1 for any other text.
int LimitOrdinalFromName(const std::string& name);
std::string CategoryName(int category);   // 6 -> "Custom16"
// A material's side flag counts as the limit category of the same name (Custom11 flag -> Custom11 category):
// the category of the lowest set bit of a side mask (bit b is CustomN with N = kFirstName + b, as for the
// categories), or -1 for an empty mask.
int CategoryOfSideMask(uint32_t mask);
// The one category a building's goods share, for a building that holds its own limit (a forester, a fishing
// dock, a herbalist) and names none. It is the category when `n` > 0 goods all count in the same one (each
// from CategoryOfSideMask, >= 0). Otherwise it is -1 (no goods, a good with no side flag, or goods in
// different categories), and the building keeps the limit it was compiled with.
int CommonCategory(const int* categories, int n);

// ---- the town's limits (class C state) --------------------------------------------------------------------
struct Limits {
    int32_t limit[kCategories];
    Limits() {
        for (int32_t& l : limit) {
            l = kDefaultLimit;
        }
    }
    bool operator==(const Limits& o) const {
        for (int i = 0; i < kCategories; ++i) {
            if (limit[i] != o.limit[i]) {
                return false;
            }
        }
        return true;
    }
};
const Limits& Current();
void Apply(const Limits& limits);                       // replace at once
void Reset();  // every limit back to kDefaultLimit (a new game, the game ends)
bool SetLimit(int category, int32_t value);             // clamped to 0..kMaxLimit; whether it changed

// ---- the stock history of the extra categories (the Town Hall's Graphs tab) -------------------------------
// Retail keeps one stock series per category in the town's history (CitizenBehavior +0x150, one sample at
// each CollectStats) for its own 21 categories only. The extra categories keep theirs here: sample i is the
// stock at retail's sample i, so the Graphs tab plots them on the same time axis. Saved with the row's record
// (wire v2); a sample the town did not record (the row was off, a save from before) reads 0.
constexpr int kMaxHistory = 1000000;  // samples per category: the most a save may carry
int HistorySize();  // samples held (the same for every category)
int32_t HistoryAt(int category, int sample);                           // 0 outside what was recorded
// sets sample `sample`; the ones before it that were not recorded are 0
void RecordHistory(int sample, const int32_t stock[kCategories]);
// replace, kCategories series (a load); false-shaped input is ignored
void SetHistory(const std::vector<std::vector<int32_t>>& series);
const std::vector<int32_t>& HistoryOf(int category);                   // for the save
void ResetHistory();

// ---- run time (the seams) ---------------------------------------------------------------------------------
// True from the frame BeginFrame found the row active and the ledger holding kLedgerSize entries until the
// game ends or the row is off. Every seam tests it first, and with the row off each seam pays
// one load and a not-taken branch.
extern bool g_ready;

// GameUpdateLoop::Update, once per frame beside the other BeginFrame calls (runtime.cpp).
void BeginFrame();

// The ledger index of the category the material's stock is also counted in, or -1 (not listed, or not ready).
// `desc` is the material's RawMaterialDescription.
int OrdinalOfMaterial(const void* desc);

// A gated workshop's own limit row: its label reads "<name> Limit" and wears the Limits window's icon, not
// the vanilla category's. `row` is the row's element subtree; no-op when it holds no "labelLimit".
// It is defined in runtime.cpp.
void StyleWorkshopRow(UI::Element* row, int category);

// The same for a workshop gated by one of the retail Custom0..9 categories (ledger entries
// kFirstRealOrdinal..kFirstOrdinal-1; `slot` 0..9): the label reads the UI mod's name for the slot and wears
// its icon. Only when the UI mod names that slot (its slot sheet has the sprite "Custom<slot>"); without it
// the row keeps the label compiled into the workshop. runtime.cpp.
void StyleWorkshopRowReal(UI::Element* row, int slot);

// ---- the rows a mod's dialogs add (Town Hall, Limits window, Status Bar) ----------------------------------
// A mod's Limits row names its category by its config's resource name: `...:resourceLimitConfigCustom12` is
// category 3. The ledger index of that row (21 + N - 1), or -1 for any other name.
// Standard C++, covered by the unit tests.
int OrdinalOfRowName(const std::string& name);

// The ledger entry a Limits row (ResourceLimitUI) edits: its config is `config` and retail's index is
// `configured`. A row named for an extra category answers its ledger index while the row is ready and -1 (an
// inert row: it shows 0 and edits nothing) otherwise; any other row answers `configured`. runtime.cpp.
int RowIndex(const ::Object::External* config, int configured);

// The stock of extra category `category` (0-based) for the Status Bar, or 0 when the row is not ready.
// It is defined in runtime.cpp.
int32_t StockOf(int category);

// ---- the town hall windows' Limits tab (townhallui.cpp) ---------------------------------------------------
// TownHallUI::OnCreated, once the window is built: adds the 21 extra limit rows to a town hall whose own
// template does not list them. runtime.cpp.
void AddTownHallRows(UI::DialogController* owner);

// UIDescription::AddControllers, after the window's own controllers: the extra rows for a window built from
// a UIDescription (the toolbar's Limits window, Template/UtilityLimits.rsc). A window without the extra
// groups gets none.
void AddLimitsWindowRows(UI::DialogInstance* dialog, ::Object::Base* dataSource);

// StatusBarUI::OnOpened: a Status Bar whose file holds the extra numbers (numberCustom10..) lists them in
// one table, the element "tableExtraStats". It is shown with the extra categories on and hidden with them
// off. runtime.cpp.
void StatusBarExtras(UI::DialogController* owner, bool hasExtraNumbers);

// CitizenBehavior::CollectStats, after retail pushed its own samples: record the extra categories' stock as
// sample `sample` (the index of the sample just pushed). No-op while the row is not ready. runtime.cpp.
void RecordStats(int sample);

// ---- the Graphs tab of the Town Hall (townhallui.cpp) -----------------------------------------------------
// The tab's combo lists retail's types; with the row ready it also lists each extra category the mod names
// (or maps materials to), and shows the UI mod's names for Custom0..9 in place of the ones compiled into the
// string table. GraphKey is 0 when there is nothing to add or rename, and changes when what to show changes
// (the combo is built again then). runtime.cpp.
struct GraphEntry {
    int         category;   // 0..20
    std::string name;
};
uint32_t GraphKey();
const std::vector<GraphEntry>& GraphEntries();
// Custom<slot>'s name for the combo (slot 0..9); empty = keep the compiled one
const std::string& RealGraphName(int slot);

// ---- the Trading Post's Purchase tab (tradeui.cpp, tradecomponent.cpp, tradecomponent_dock.cpp) -----------
// A trade post lists the goods categories it can buy in its TradeDescription (`_resourceGroups`: real flags,
// a sprite, a text). With the row ready, the extension appends a group for each extra category the mod names,
// to every trade description whose sprite sheet and string table carry the category's "Custom<N>" sprite and
// "Custom<N>LimitShort" text (the UI mod's). An appended group has no real flags: its flag word is
// kExtraGroupMarker | category, and a good matches it by its side flag (OrderMatches). The groups are taken
// off again when the row is off.
// bits 28..31 of a real mask are unnamed, not guaranteed free
constexpr uint32_t kExtraGroupMarker = 0x80000000u;
// An appended entry only: the row ready, the marker bit, nothing else above the category byte and a category
// in range. So a real mask that happens to carry bit 31 (a mod's "any good" 0xFFFFFFFF) is matched by
// retail's `mask & flags` whatever the row says, and a game with the row off is exactly retail.
inline bool IsExtraGroup(uint32_t flags) {
    return g_ready && (flags & 0xFFFFFF00u) == kExtraGroupMarker &&
           (flags & 0xFFu) < static_cast<uint32_t>(kCategories);
}
inline int ExtraGroupCategory(uint32_t flags) {
    return static_cast<int>(flags & 0xFFu);
}
// Whether a good belongs to a post's buy order: retail's `flags & mask` for a real group, the side flag for
// an appended one. runtime.cpp.
bool OrderMatches(uint32_t orderMask, const ::RawMaterialDescription* material);

// A merchant of a trade description, as the seams see it (tradeui_buyentries.cpp, tradeui_price.cpp).
enum class MerchantMask { Sell, Want, Buy };
// Whether a good belongs to one of a merchant's three flag masks: retail's `mask & flags`, or one of the side
// flags the table gave that merchant for the mask. `mask` is the merchant's own real mask; `merchant` and
// `material` may be null (no match). runtime.cpp.
bool MerchantMatches(const ::TradeMerchant* merchant, MerchantMask which, uint32_t mask,
    const ::RawMaterialDescription* material);

// ---- the Market's fill ratios (marketwork.cpp) ------------------------------------------------------------
// A market keeps a list of (flags, ratio) entries (MarketDescription::_ratios) and its haulers fetch what the
// market holds least of. With the row ready the list grows by the entries the table gives that market
// (MarketLine). An extra entry's flag word is kExtraGroupMarker | category and a good matches it by its side
// flag (OrderMatches), as for the Purchase tab's appended groups. The list is empty when the row is off
// or when the table names nothing.
struct MarketExtra {
    uint32_t flags;
    float ratio;
};
// An edit of one compiled fill entry (bacc /extraflags, the entry's own `_flags`): real bits taken out and
// put in. An entry the edit leaves with no real bit was only the carrier of side flags (its side entries are
// in MarketPlan::entries) and is left out.
struct MarketItemEdit {
    uint32_t dropReal = 0;
    uint32_t addReal = 0;
    bool     touched = false;
};
struct MarketPlan {
    std::vector<MarketItemEdit> items;   // by index into the description's own entries (empty: none edited)
    std::vector<MarketExtra> entries;    // then these follow the rest
};
// null when the row is off or the table names nothing for this market. runtime.cpp
const MarketPlan* MarketPlanOf(const ::MarketDescription* desc);

// The save-tail codec for the row's per-town limits (save_state.cpp; registered in state_codecs.cpp).
const SaveTail::StateCodec& Codec();

}  // namespace ExtraLimits
}  // namespace Ext
