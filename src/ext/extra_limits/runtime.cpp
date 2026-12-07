// src/ext/extra_limits/runtime.cpp -- ext.extra_flags_limits' game glue (NOT RETAIL; exe only)
//
// docs/extensions/handins/EXTRAFLAGSLIMITS.md. Once per frame (GameUpdateLoop::Update, beside the other
// BeginFrame calls) this code:
//   * grows the town's ledger (CitizenBehavior::professionResources) from retail's 21 entries to kLedgerSize,
//     the new entries starting empty with the town's saved / default limit;
//   * finds, among the loaded resources, the goods that carry a side flag (looked up by path when first asked
//     for, OrdinalOfMaterial) and the recipes and buildings that name a limit category in their own entries
//     (object_entries.h): a recipe's `materialType` or a building's limit field is set to the category, so
//     retail's production gate -- stock >= limit stops the job -- works on it; the originals are put back
//     when the game ends or the row is off;
//   * copies the town's limits into the ledger's `maxCount` entries.
// The first frame after the row goes inactive (the game ended, or a game without the row began) puts every
// recipe back to the category it was compiled with.

// The runtime type headers first (moddialog.cpp's note: Volume.h's Rectangle).
#include "object/External.h"
#include "object/Internal.h"
#include "object/TypeInfo.h"
#include "ui/StringTable.h"
#include "ui/LabelElement.h"
#include "ui/Sprite.h"
#include "ui/SpriteSheet.h"
#include "ui/String.h"
#include "ui/Element.h"
#include "ui/ElementDescription.h"
#include "ui/GroupElement.h"
#include "ui/TableDescription.h"
#include "collection/Collection.h"
#include "ui/Dialog.h"
#include "ui/DialogController.h"
#include "ui/DialogControllerConfig.h"
#include "ui/DialogInstance.h"
#include "Dialog/ResourceLimitUI.h"
#include "system/String.h"
#include "system/Filename.h"
#include "Game/GameUpdateLoop.h"
#include "Component/Description.h"
#include "Component/RawMaterialDescription.h"
#include <cstring>
#include <utility>
#include "Component/TradeDescription.h"
#include "Component/MarketDescription.h"
#include "system/MemoryAllocator.h"
#include "Component/ComponentDescription.h"
#include "Component/ConsumeProduceDescription.h"
#include "Component/CropFieldDescription.h"
#include "Component/FishingDescription.h"
#include "Component/ForesterDescription.h"
#include "Component/HerbalistDescription.h"
#include "Component/HuntDescription.h"
#include "Component/NaturalResourceDescription.h"
#include "Component/LivestockDescription.h"
#include "Component/OrchardDescription.h"
#include "Entity/CitizenBehavior.h"

#include "ext/extra_flags/extra_flags.h"
#include "ext/extra_limits/extra_limits.h"
#include "ext/rescan_stamp.h"
#include "ext/registry.h"
#include "ext/object_entries.h"

#include <cstdint>
#include <cstdio>
#include <cctype>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

// Not `printf`: the release build strips that (src/app/log_strip.h). The trace stays on stderr.
#define XLOG(...) std::fprintf(stderr, __VA_ARGS__)

namespace Ext {
namespace ExtraLimits {

namespace {


constexpr int kRescanFrames = 600;   // a mod's blocks that load late are patched within about ten seconds

uint32_t s_epoch = ~0u;
// RawMaterialDescription* -> ledger ordinal, or -1 (no side flag)
std::unordered_map<const void*, int> s_material;
int      s_framesToScan = 0;
Ext::ResourceStamp s_stamp;   // the loaded resources of the last walk (rescan_stamp.h)

// True when the game has loaded or dropped resources since the last walk. The stamp is taken here.
bool NewResources(Ext::ResourceStamp& stamp) {
    const ::Object::ExternalFactory* factory = ::Object::ExternalFactory::_singleton;
    if (factory == nullptr) {
        return true;
    }
    const int32_t count = static_cast<int32_t>(factory->_resources._count);
    const int32_t generation = static_cast<int32_t>(factory->_generation);
    if (!stamp.Changed(count, generation)) {
        return false;
    }
    stamp.Take(count, generation);
    return true;
}

struct Patched {
    ConsumeProduceDescription* desc;
    std::string                path;       // the block's normalised path
    std::vector<uint32_t>      original;   // each recipe's materialType before the patch
};
std::vector<Patched> s_patched;

std::string PathOf(const ::Object::External* e) {
    const System::Filename path = e->GetPath();
    return path._data != nullptr ? ObjectEntries::NormalizePath(path._data) : std::string();
}

// The descriptions of a type the factory holds now: a restore only touches one of those (a patched
// description can be gone when the resources were freed or loaded again before the restore runs).
std::unordered_set<const void*> LiveOfType(uint32_t typeId) {
    std::unordered_set<const void*> live;
    ::Object::ExternalFactory* factory = ::Object::ExternalFactory::_singleton;
    if (factory == nullptr) {
        return live;
    }
    const ::Object::External* prev = nullptr;
    int guard = 0;
    while ((prev = factory->FindNext(typeId, prev)) != nullptr && guard++ < 50000) {
        live.insert(prev);
    }
    return live;
}

void RestoreRecipes() {
    std::unordered_set<const void*> live;
    if (!s_patched.empty()) {
        live = LiveOfType(ConsumeProduceDescription::TypeId());
    }
    for (Patched& p : s_patched) {
        ConsumeProduceDescription* d = p.desc;
        if (d == nullptr || live.count(d) == 0 || d->_recipes == nullptr) {
            continue;
        }
        const int n = d->_recipeCount < static_cast<int>(p.original.size()) ? d->_recipeCount
            : static_cast<int>(p.original.size());
        for (int i = 0; i < n; ++i) {
            d->_recipes[i].materialType = p.original[static_cast<size_t>(i)];
        }
    }
    s_patched.clear();
}

bool AlreadyPatched(const ConsumeProduceDescription* d) {
    for (const Patched& p : s_patched)
        if (p.desc == d) {
            return true;
        }
    return false;
}

// The category a recipe's product is counted in: its CustomN side flag; -1 for none.
int CategoryOfProduct(const ::Object::External* product) {
    if (product == nullptr) {
        return -1;
    }
    const std::string path = PathOf(product);
    const size_t colon = path.find(':');
    const std::string key = (colon == std::string::npos ? path : path.substr(0, colon)) + ":rawmaterial";
    return CategoryOfSideMask(ExtraFlags::PathExt(key));
}

// The ledger entry of a good that an entry gave a retail category (Custom0..9, ledger entries 11..20) by
// changing its own flags: the one Custom flag it now has. -1 when no entry touches its flags or it has none
// or several. Retail recipes name their limit by the category the mod author gave the good; a mod that moves
// goods between the ten retail categories must move the recipes' gate with them, or a lumber mill keeps
// stopping at the limit of whatever the old category was. A recipe's product is the good's ":resource" block;
// its flags are on the ":rawmaterial" block of the same file. The raw materials by path, indexed again at the
// start of each PatchRecipes (blocks load late).
std::unordered_map<std::string, const RawMaterialDescription*> s_rawByPath;

void IndexRawMaterials() {
    s_rawByPath.clear();
    ::Object::ExternalFactory* factory = ::Object::ExternalFactory::_singleton;
    if (factory == nullptr) {
        return;
    }
    const uint32_t tid = RawMaterialDescription::TypeId();
    const ::Object::External* prev = nullptr;
    int guard = 0;
    while ((prev = factory->FindNext(tid, prev)) != nullptr && guard++ < 50000) {
        if (!::Object::IsDerivedFromNullSafe(prev, tid)) {
            continue;
        }
        s_rawByPath[PathOf(prev)] = static_cast<const RawMaterialDescription*>(prev);
    }
}

int RealOrdinalOfProduct(const ::Object::External* product) {
    if (product == nullptr) {
        return -1;
    }
    const std::string path = PathOf(product);
    const size_t colon = path.find(':');
    const std::string key = (colon == std::string::npos ? path : path.substr(0, colon)) + ":rawmaterial";
    if (!ExtraFlags::PathTouchesRealFlags(key)) {
        return -1;
    }
    const auto raw = s_rawByPath.find(key);
    if (raw == s_rawByPath.end()) {
        return -1;
    }
    const uint32_t custom = (raw->second->_flags >> 18) & 0x3FFu;
    if (custom == 0 || (custom & (custom - 1)) != 0) {
        return -1;
    }
    int bit = 0;
    while (((custom >> bit) & 1u) == 0) {
        ++bit;
    }
    return kFirstRealOrdinal + bit;
}

// The consumeproduce blocks among the loaded resources whose recipes are gated by an extra category: a recipe
// with its own limit entry is gated by it; otherwise a recipe whose product is counted in a category is gated
// by that one (a yard that makes Lumber and Firewood gates only the Lumber recipes). A recipe in neither case
// keeps its own limit.
void PatchRecipes() {
    ::Object::ExternalFactory* factory = ::Object::ExternalFactory::_singleton;
    if (factory == nullptr) {
        return;
    }
    IndexRawMaterials();
    const uint32_t tid = ConsumeProduceDescription::TypeId();
    const ::Object::External* prev = nullptr;
    int guard = 0;
    while ((prev = factory->FindNext(tid, prev)) != nullptr && guard++ < 50000) {
        if (!::Object::IsDerivedFromNullSafe(prev, tid)) {
            continue;
        }
        ConsumeProduceDescription* d =
            const_cast<ConsumeProduceDescription*>(static_cast<const ConsumeProduceDescription*>(prev));
        if (AlreadyPatched(d) || d->_recipes == nullptr || d->_recipeCount <= 0) {
            continue;
        }
        const std::string path = PathOf(prev);
        // a product's own limit entry (`_products[N]._resourceLimit`) names that recipe's category and wins
        // over its product's flag
        std::unordered_map<int, int> own;
        {
            std::vector<std::pair<std::string, std::string>> entries;
            ObjectEntries::Of(prev, entries);
            for (const auto& en : entries) {
                std::string list, member;
                int index = 0;
                if (!ObjectEntries::SplitListPath(en.first, list, index, member) || list != "_products"
                        || member != "_resourceLimit") {
                    continue;
                }
                const int row = LimitOrdinalFromName(en.second);
                if (row >= 0) {
                    own[index] = row;
                }
            }
        }
        Patched p;
        p.desc = d;
        p.path = path;
        int gated = 0;
        for (int i = 0; i < d->_recipeCount; ++i) {
            p.original.push_back(d->_recipes[i].materialType);
            const auto mine = own.find(i);
            int ordinal;
            if (mine != own.end()) {
                ordinal = mine->second;
            } else {
                const int c = CategoryOfProduct(d->_recipes[i].product);
                ordinal = c >= 0 ? kFirstOrdinal + c : RealOrdinalOfProduct(d->_recipes[i].product);
            }
            if (ordinal < 0 || static_cast<uint32_t>(ordinal) == d->_recipes[i].materialType) {
                continue;
            }
            d->_recipes[i].materialType = static_cast<uint32_t>(ordinal);
            ++gated;
        }
        if (gated == 0) {
            continue;
        }
        XLOG("[ExtraLimits] %s: %d of %d recipe(s) gated by another category\n", path.c_str(), gated,
            d->_recipeCount);
        s_patched.push_back(std::move(p));
    }
}

// ---- the limit of the other buildings (bacc /extraflags) --------------------------------------------------
// A crop field, forester, hunter, fishing dock, herbalist, livestock pen and orchard each hold the town stock
// row they stop at in one number. The compiled number is retail's. A `_resourceLimit` entry (the author's
// second line) replaces it with the ledger row of the new category; RestoreLimitFields puts the compiled
// number back when the game ends or the row goes off.
struct LimitClass {
    uint32_t typeId;
    uint32_t* (*field)(::Object::External*);
    // The category the building's own goods count in when its object names no limit (CommonCategory), or -1.
    // Null for a building whose description does not name its goods (hunter, crop field, orchard) or whose
    // goods are not what its limit counts (livestock pen).
    int (*product)(const ::Object::External*);
};
struct LimitFieldPatch {
    uint32_t                  typeId;
    const ::Object::External* desc;
    uint32_t*                 field;
    uint32_t                  original;
};
std::vector<LimitFieldPatch> s_limitPatched;
std::unordered_set<const void*> s_limitSeen;   // descriptions already looked at this epoch (patched or not)

// The category of a good's template (CategoryOfProduct); a null good counts as none.
int CategoryOfGood(const ComponentDescription* good) {
    return CategoryOfProduct(good);
}

// A forester: the tree's raw material (the natural resource's `_rawMaterial`, the class' +0x20 pointer).
int ForesterProduct(const ::Object::External* e) {
    const ForesterDescription* f = static_cast<const ForesterDescription*>(e);
    if (f->_naturalResource == nullptr) {
        return -1;
    }
    const NaturalResourceDescription* tree =
        f->_naturalResource->FindDescription<NaturalResourceDescription>();
    return tree == nullptr ? -1 : CategoryOfGood(tree->_building);
}

// A fishing dock: its fish.
int FishingProduct(const ::Object::External* e) {
    return CategoryOfGood(static_cast<const FishingDescription*>(e)->_fish);
}

// A herbalist: every herb it gathers, which must count in one category.
int HerbalistProduct(const ::Object::External* e) {
    const HerbalistDescription* h = static_cast<const HerbalistDescription*>(e);
    std::vector<int> categories;
    for (int i = 0; i < h->_herbCount && h->_herbs != nullptr; ++i) {
        categories.push_back(CategoryOfGood(h->_herbs[i]));
    }
    return CommonCategory(categories.data(), static_cast<int>(categories.size()));
}

std::vector<LimitClass> LimitClasses() {
    return {
        {CropFieldDescription::TypeId(), [](::Object::External* e) {
            return &static_cast<CropFieldDescription*>(e)->_type;
        }, nullptr},
        {FishingDescription::TypeId(), [](::Object::External* e) {
            return &static_cast<FishingDescription*>(e)->_resourceLimit;
        }, FishingProduct},
        {ForesterDescription::TypeId(), [](::Object::External* e) {
            return &static_cast<ForesterDescription*>(e)->_type;
        }, ForesterProduct},
        {HerbalistDescription::TypeId(), [](::Object::External* e) {
            return &static_cast<HerbalistDescription*>(e)->_resourceLimit;
        }, HerbalistProduct},
        {HuntDescription::TypeId(), [](::Object::External* e) {
            return &static_cast<HuntDescription*>(e)->_type;
        }, nullptr},
        {LivestockDescription::TypeId(), [](::Object::External* e) {
            return &static_cast<LivestockDescription*>(e)->_type;
        }, nullptr},
        {OrchardDescription::TypeId(), [](::Object::External* e) {
            return &static_cast<OrchardDescription*>(e)->_type;
        }, nullptr},
    };
}

void RestoreLimitFields() {
    if (!s_limitPatched.empty()) {
        ::Object::ExternalFactory* factory = ::Object::ExternalFactory::_singleton;
        if (factory != nullptr) {
            for (const LimitClass& lc : LimitClasses()) {
                const ::Object::External* prev = nullptr;
                int guard = 0;
                while ((prev = factory->FindNext(lc.typeId, prev)) != nullptr && guard++ < 50000) {
                    for (const LimitFieldPatch& p : s_limitPatched) {
                        if (p.desc == prev && p.typeId == lc.typeId
                                && ::Object::IsDerivedFromNullSafe(prev, lc.typeId)) {
                            *p.field = p.original;   // only a description the factory still holds is touched
                            break;
                        }
                    }
                }
            }
        }
        s_limitPatched.clear();
    }
    s_limitSeen.clear();
}

void PatchLimitFields() {
    ::Object::ExternalFactory* factory = ::Object::ExternalFactory::_singleton;
    if (factory == nullptr) {
        return;
    }
    for (const LimitClass& lc : LimitClasses()) {
        const ::Object::External* prev = nullptr;
        int guard = 0;
        while ((prev = factory->FindNext(lc.typeId, prev)) != nullptr && guard++ < 50000) {
            if (!::Object::IsDerivedFromNullSafe(prev, lc.typeId)) {
                continue;
            }
            if (!s_limitSeen.insert(prev).second) {
                continue;
            }
            std::vector<std::pair<std::string, std::string>> entries;
            ObjectEntries::Of(prev, entries);
            // the object names a limit of its own (the author's second line): that one rules
            bool named = false;
            for (const auto& en : entries) {
                if (en.first != "_resourceLimit") {
                    continue;
                }
                const int row = LimitOrdinalFromName(en.second);
                uint32_t* field = lc.field(const_cast<::Object::External*>(prev));
                if (row < 0) {
                    continue;
                }
                named = true;
                if (*field == static_cast<uint32_t>(row)) {
                    break;
                }
                s_limitPatched.push_back({lc.typeId, prev, field, *field});
                XLOG("[ExtraLimits] %s: limit row %u -> %d (the compiled object)\n", PathOf(prev).c_str(),
                    static_cast<unsigned>(*field), row);
                *field = static_cast<uint32_t>(row);
                break;
            }
            // No limit named: a building that names its goods (forester, fishing dock, herbalist) follows
            // them when they all count in one new category (a CustomN side flag, as a workshop's recipes
            // do). Otherwise it keeps the limit it was compiled with.
            if (!named && lc.product != nullptr) {
                const int category = lc.product(prev);
                if (category >= 0) {
                    uint32_t* field = lc.field(const_cast<::Object::External*>(prev));
                    const int row = kFirstOrdinal + category;
                    if (*field != static_cast<uint32_t>(row)) {
                        s_limitPatched.push_back({lc.typeId, prev, field, *field});
                        XLOG("[ExtraLimits] %s: limit row %u -> %d (from its goods)\n", PathOf(prev).c_str(),
                            static_cast<unsigned>(*field), row);
                        *field = static_cast<uint32_t>(row);
                    }
                }
            }
        }
    }
}

// The town's ledger at kLedgerSize entries, the new ones empty.
void GrowLedger(CitizenBehavior* town) {
    ProfessionResourceArray& ledger = town->professionResources;
    const int32_t from = ledger._size;
    ledger.SetSize(kLedgerSize);
    ProfessionResourceEntry* rows = ledger._data;
    if (rows == nullptr) {
        return;
    }
    for (int32_t i = from; i < kLedgerSize; ++i) {
        ProfessionResourceEntry& e = rows[i];
        e.currentCount = 0;
        e.previousCount = 0;
        // a ledger shorter than retail's own 21 rows is not ours to limit: only the extra rows have a limit
        e.maxCount = i >= kFirstOrdinal ? Current().limit[i - kFirstOrdinal] : 0;
        e.consumedCount = 0;
        e.producedCount = 0;
        e._pad14 = 0;
        e.timer._ticks = 0;
    }
    XLOG("[ExtraLimits] the town's ledger grown from %d to %d entries\n", static_cast<int>(from),
        kLedgerSize);
}

// The names of the 21 extra rows (the Limits window, the Town Hall, the status bar, the workshops' limit
// rows, the Graphs tab) are the UI mod's own: its string table Dialog/NewLimitStringTable.rsc:gameDialogs
// carries Custom<N>Limit, Custom<N>LimitShort, Custom<N>LimitTip, Custom<N>Tip and Custom<N>Graph for N =
// 10..30, as it does for Custom0..9. The extension writes no text of its own.
const char* const kGameDialogs = "Dialog/NewLimitStringTable.rsc:gameDialogs";
// The slot icons are sprites of the UI mod's limit sheet, one for each slot, named
// LimitCustom0 .. LimitCustom30 after the slot's number.
const char* const kLimitSheet = "Dialog/NewLimitSpriteSheet.rsc";
std::string SlotSprite(int slot) {
    return "LimitCustom" + std::to_string(slot);
}

// What the Graphs tab of the Town Hall shows beyond retail's types (ApplyGraphNames fills these in).
std::vector<GraphEntry> s_graphEntries;
std::string s_realGraphName[kFirstOrdinal - kFirstRealOrdinal];
uint32_t s_graphKey = 0;

std::string TextOf(UI::StringTable* table, const std::string& key) {
    const int32_t n = table->GetCount();
    for (int32_t k = 0; k < n; ++k) {
        const UI::StringTable::TextEntry& entry = table->_entries._data[k];
        if (entry.name._data == nullptr || key != entry.name._data || entry.text._data == nullptr) {
            continue;
        }
        return entry.text._data;
    }
    return std::string();
}

// The names for the Graphs combo: the extra categories the UI mod names (the name is the string table's
// "Custom<N>Graph"; without the key, the category's own name "Custom<N>"), and Custom0..9's name, read from
// the UI mod's own copy of the kit's NewLimitStringTable ("Custom3Limit" = "Industrial Fuel Limit"), when
// that mod names the slots (its slot sheet has the sprite "Custom0"); without it the compiled names stay.
void ApplyGraphNames(::Object::ExternalFactory* factory) {
    s_graphEntries.clear();
    for (std::string& n : s_realGraphName) {
        n.clear();
    }
    uint32_t key = 2166136261u;
    auto mix = [&key](const std::string& s) {
        for (unsigned char ch : s) {
            key = (key ^ ch) * 16777619u;
        }
        key = (key ^ 0xffu) * 16777619u;
    };
    const ::Object::External* sheet = factory->FindOrLoad(System::Filename(kLimitSheet));
    const ::Object::External* strings = factory->FindOrLoad(System::Filename(kGameDialogs));
    for (int c = 0; c < kCategories; ++c) {
        if (!::Object::IsDerivedFromNullSafe(strings, UI::StringTable::TypeId())) {
            break;
        }
        // the UI mod does not name it
        if (TextOf(const_cast<UI::StringTable*>(static_cast<const UI::StringTable*>(strings)),
                CategoryName(c) + "LimitShort").empty()) {
            continue;
        }
        std::string name;
        if (::Object::IsDerivedFromNullSafe(strings, UI::StringTable::TypeId()))
            name = TextOf(const_cast<UI::StringTable*>(static_cast<const UI::StringTable*>(strings)),
                CategoryName(c) + "Graph");
        if (name.empty()) {
            name = CategoryName(c);
        }
        s_graphEntries.push_back({ c, name });
        mix(name);
    }
    if (::Object::IsDerivedFromNullSafe(sheet, UI::SpriteSheet::TypeId())
            && ::Object::IsDerivedFromNullSafe(strings, UI::StringTable::TypeId())) {
        auto* sheetPtr = const_cast<UI::SpriteSheet*>(static_cast<const UI::SpriteSheet*>(sheet));
        UI::Sprite first(::Object::ExternalPtr<UI::SpriteSheet>(sheetPtr),
                         System::String(SlotSprite(0).c_str()));
        if (first.spriteIndex >= 0) {
            UI::StringTable* table =
                const_cast<UI::StringTable*>(static_cast<const UI::StringTable*>(strings));
            for (int slot = 0; slot < kFirstOrdinal - kFirstRealOrdinal; ++slot) {
                std::string name = TextOf(table, "Custom" + std::to_string(slot) + "Limit");
                const std::string suffix = " Limit";
                if (name.size() > suffix.size()
                        && name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0)
                    name.resize(name.size() - suffix.size());
                s_realGraphName[slot] = name;
                mix(name);
            }
        }
    }
    s_graphKey = s_graphEntries.empty() && s_realGraphName[0].empty() ? 0u : (key | 1u);
}

// ---- the trade descriptions' goods groups (the Purchase tab) ----------------------------------------------
struct GroupPatch {
    TradeDescription* desc;
    int               original;   // the description's own group count
    int               extended;   // with the appended ones
};
std::vector<GroupPatch> s_groupPatches;

bool HasSprite(UI::SpriteSheet* sheet, const std::string& name) {
    if (sheet == nullptr) {
        return false;
    }
    UI::Sprite sprite(::Object::ExternalPtr<UI::SpriteSheet>(sheet), System::String(name.c_str()));
    return sprite.spriteIndex >= 0;
}

// Append a group for each extra category the mod names to every trade description that can show it. A
// description whose own sprite sheet and string table do not have the category's "Custom<N>" sprite and
// "Custom<N>LimitShort" text is left alone. The appended entries stay in the buffer when they are taken off
// (RestoreTradeGroups), so a description is only ever grown once per run.
void ExtendTradeGroups() {
    ::Object::ExternalFactory* factory = ::Object::ExternalFactory::_singleton;
    if (factory == nullptr) {
        return;
    }
    const uint32_t tid = TradeDescription::TypeId();
    const ::Object::External* prev = nullptr;
    int guard = 0;
    while ((prev = factory->FindNext(tid, prev)) != nullptr && guard++ < 50000) {
        if (!::Object::IsDerivedFromNullSafe(prev, tid)) {
            continue;
        }
        TradeDescription* desc = const_cast<TradeDescription*>(static_cast<const TradeDescription*>(prev));
        bool patched = false;
        for (GroupPatch& p : s_groupPatches) {
            if (p.desc == desc) {
                patched = true;
            }
        }
        if (patched) {
            continue;
        }
        if (desc->_pairs == nullptr || desc->_pairCount <= 0 || desc->_resourceSpriteSheet == nullptr
                || desc->_resourceStringTable == nullptr) {
            continue;
        }
        std::vector<int> add;
        for (int c = 0; c < kCategories; ++c) {
            const std::string n = std::to_string(kFirstName + c);
            if (!HasSprite(desc->_resourceSpriteSheet, SlotSprite(kFirstName + c))) {
                continue;
            }
            if (TextOf(desc->_resourceStringTable, "Custom" + n + "LimitShort").empty()) {
                continue;
            }
            add.push_back(c);
        }
        if (add.empty()) {
            continue;
        }
        const int original = desc->_pairCount;
        const int total = original + static_cast<int>(add.size());
        if (desc->_pairCap < total) {
            TradeGoodsCategory* buf = static_cast<TradeGoodsCategory*>(
                System::MemoryAllocator::MemAlloc(static_cast<uint64_t>(total) * sizeof(TradeGoodsCategory),
                8));
            if (buf == nullptr) {
                continue;
            }
            std::memcpy(static_cast<void*>(buf), static_cast<const void*>(desc->_pairs),
                static_cast<size_t>(original) * sizeof(TradeGoodsCategory));
            System::MemoryAllocator::MemFree(desc->_pairs);  // the entries were moved by bytes, not destroyed
            desc->_pairs = buf;
            desc->_pairCap = total;
        }
        for (size_t i = 0; i < add.size(); ++i) {
            TradeGoodsCategory* g = desc->_pairs + original + i;
            std::memset(static_cast<void*>(g), 0, sizeof(TradeGoodsCategory));
            g->rawMaterialFlags = kExtraGroupMarker | static_cast<uint32_t>(add[i]);
            const std::string n = std::to_string(kFirstName + add[i]);
            ::new (&g->spriteName) System::String(SlotSprite(kFirstName + add[i]).c_str());
            ::new (&g->textName) System::String(("Custom" + n + "LimitShort").c_str());
        }
        desc->_pairCount = total;
        s_groupPatches.push_back({ desc, original, total });
        XLOG("[ExtraLimits] %d extra goods group(s) added to a trade description (now %d)\n",
            static_cast<int>(add.size()), total);
    }
}

// Take the appended groups off again (the row went off, the game ended). Only the descriptions that the
// factory still holds are touched.
void RestoreTradeGroups() {
    if (s_groupPatches.empty()) {
        return;
    }
    ::Object::ExternalFactory* factory = ::Object::ExternalFactory::_singleton;
    if (factory != nullptr) {
        const uint32_t tid = TradeDescription::TypeId();
        const ::Object::External* prev = nullptr;
        int guard = 0;
        while ((prev = factory->FindNext(tid, prev)) != nullptr && guard++ < 50000) {
            for (const GroupPatch& p : s_groupPatches) {
                if (p.desc != prev || !::Object::IsDerivedFromNullSafe(prev, tid)) {
                    continue;
                }
                if (p.desc->_pairCount >= p.extended) {
                    for (int k = p.original; k < p.extended; ++k) {
                        p.desc->_pairs[k].~TradeGoodsCategory();
                    }
                    p.desc->_pairCount = p.original;
                }
                break;
            }
        }
    }
    s_groupPatches.clear();
}

// ---- the merchants' side flags ----------------------------------------------------------------------------
struct MerchantSide {
    uint32_t sell = 0;
    uint32_t want = 0;
    uint32_t buy = 0;
    uint32_t realSell = 0;
    uint32_t realWant = 0;
    uint32_t realBuy = 0;
    uint32_t dropSell = 0;
    uint32_t dropWant = 0;
    uint32_t dropBuy = 0;
};
std::unordered_map<const TradeMerchant*, MerchantSide> s_merchantSide;
// what the last rescan said (it runs every few seconds: say it only when the result changed); -1 again
// when a new town starts, so that town gets its own line
int s_loggedMerchants = -1;
int s_loggedLists = -1;
int s_loggedMarkets = -1;
int s_loggedEntries = -1;

// Find the merchants in the loaded trade descriptions whose lists carry side flags or real-flag changes, and
// keep the masks of those lists.
void BindTradeMerchants() {
    s_merchantSide.clear();
    int fromObjects = 0;
    ::Object::ExternalFactory* factory = ::Object::ExternalFactory::_singleton;
    if (factory == nullptr) {
        return;
    }
    const uint32_t tid = TradeDescription::TypeId();
    const ::Object::External* prev = nullptr;
    int guard = 0;
    while ((prev = factory->FindNext(tid, prev)) != nullptr && guard++ < 50000) {
        if (!::Object::IsDerivedFromNullSafe(prev, tid)) {
            continue;
        }
        const TradeDescription* desc = static_cast<const TradeDescription*>(prev);
        if (desc->_merchants == nullptr || desc->_merchantCount <= 0) {
            continue;
        }
        const std::string path = PathOf(prev);
        // the side values and real-flag changes the description carries (`_merchants[N]._sellFlags` etc.)
        std::vector<std::pair<std::string, std::string>> entries;
        ObjectEntries::Of(prev, entries);
        for (const auto& en : entries) {
            std::string list, member;
            int index = 0;
            if (!ObjectEntries::SplitListPath(en.first, list, index, member) || list != "_merchants"
                    || index >= desc->_merchantCount) {
                continue;
            }
            const int which = member == "_sellFlags" ? 0 : member == "_wantFlags" ? 1 : member == "_buyFlags"
                ? 2 : -1;
            ExtraFlags::FlagDelta d;
            if (which < 0 || !ExtraFlags::ParseFlagDelta(en.second, d)) {
                continue;
            }
            MerchantSide& side = s_merchantSide[desc->_merchants + index];
            if (which == 0) {
                side.sell |= d.side;
                side.realSell |= d.addReal;
                side.dropSell |= d.removeReal;
            }
            else if (which == 1) {
                side.want |= d.side;
                side.realWant |= d.addReal;
                side.dropWant |= d.removeReal;
            }
            else {
                side.buy |= d.side;
                side.realBuy |= d.addReal;
                side.dropBuy |= d.removeReal;
            }
            ++fromObjects;
        }
    }
    // the rescan runs every few seconds: say it only when the result changed
    if (s_loggedMerchants != static_cast<int>(s_merchantSide.size()) || s_loggedLists != fromObjects) {
        s_loggedMerchants = static_cast<int>(s_merchantSide.size());
        s_loggedLists = fromObjects;
        XLOG("[ExtraLimits] %d merchant(s) deal in extra flags (%d list(s))\n",
            s_loggedMerchants, fromObjects);
    }
}

// ---- the markets' extra fill ratios -----------------------------------------------------------------------
std::unordered_map<const MarketDescription*, MarketPlan> s_marketExtras;

void BindMarkets() {
    s_marketExtras.clear();
    int fromObjects = 0;
    ::Object::ExternalFactory* factory = ::Object::ExternalFactory::_singleton;
    if (factory == nullptr) {
        return;
    }
    const uint32_t tid = MarketDescription::TypeId();
    const ::Object::External* prev = nullptr;
    int guard = 0;
    while ((prev = factory->FindNext(tid, prev)) != nullptr && guard++ < 50000) {
        if (!::Object::IsDerivedFromNullSafe(prev, tid)) {
            continue;
        }
        const std::string path = PathOf(prev);
        // the fill entries' own side flags and real-flag changes (bacc /extraflags): `_fillType[N]._flags`; a
        // side flag gets an entry of its own with the entry's ratio
        const MarketDescription* desc = static_cast<const MarketDescription*>(prev);
        std::vector<std::pair<std::string, std::string>> entries;
        ObjectEntries::Of(prev, entries);
        for (const auto& en : entries) {
            std::string list, member;
            int index = 0;
            if (!ObjectEntries::SplitListPath(en.first, list, index, member) || list != "_fillType"
                    || member != "_flags") {
                continue;
            }
            if (desc->_ratios == nullptr || index >= desc->_ratioCount) {
                continue;
            }
            ExtraFlags::FlagDelta d;
            if (!ExtraFlags::ParseFlagDelta(en.second, d)) {
                continue;
            }
            MarketPlan& plan = s_marketExtras[desc];
            if (plan.items.size() < static_cast<size_t>(desc->_ratioCount)) {
                plan.items.resize(static_cast<size_t>(desc->_ratioCount));
            }
            MarketItemEdit& edit = plan.items[static_cast<size_t>(index)];
            edit.dropReal |= d.removeReal;
            edit.addReal |= d.addReal;
            edit.touched = true;
            for (int b = 0; b < ExtraFlags::kFlags; ++b) {
                if ((d.side >> b) & 1u) {
                    plan.entries.push_back(MarketExtra{kExtraGroupMarker | static_cast<uint32_t>(b),
                                                       desc->_ratios[index].ratio});
                }
            }
            ++fromObjects;
        }
    }
    if (s_loggedMarkets != static_cast<int>(s_marketExtras.size()) || s_loggedEntries != fromObjects) {
        s_loggedMarkets = static_cast<int>(s_marketExtras.size());
        s_loggedEntries = fromObjects;
        XLOG("[ExtraLimits] %d market(s) keep extra flags stocked (%d entr%s)\n",
            s_loggedMarkets, fromObjects, fromObjects == 1 ? "y" : "ies");
    }
}

// ---- the string table sets (SPIKE) ------------------------------------------------------------------------
// A mod ships a string table twice: `<dir>/<File>.rsc:<name>`, which the dialogs name and the game reads, and
// `<dir>/<File>Extra.rsc:<name>`, the set for the extension. While the row is on, the texts of the second
// replace the texts of the first, entry by entry (by name), so every dialog that names the first shows the
// second; the originals are put back when the row goes off or the game ends. A table that has no twin, and
// an entry the twin lacks, is left as it is. Both files must be loaded when the game starts (the mod's
// manifest).
struct TextSwap {
    UI::StringTable* table;
    int32_t          index;
    System::String   original;
};
// The originals are engine strings (reference counted through the engine's allocator), which is gone when
// the process's exit handlers run: a static vector of them would release them then and crash. So the list
// lives on the heap and is never destroyed.
static std::vector<TextSwap>& TextSwaps() {
    static std::vector<TextSwap>* list = new std::vector<TextSwap>();
    return *list;
}
static std::unordered_set<const void*> s_swappedTables;

static void ApplyStringSets() {
    ::Object::ExternalFactory* factory = ::Object::ExternalFactory::_singleton;
    if (factory == nullptr) {
        return;
    }
    const uint32_t tid = UI::StringTable::TypeId();
    const ::Object::External* prev = nullptr;
    int guard = 0;
    int tables = 0;
    int texts = 0;
    while ((prev = factory->FindNext(tid, prev)) != nullptr && guard++ < 50000) {
        if (!::Object::IsDerivedFromNullSafe(prev, tid)) {
            continue;
        }
        const std::string path = PathOf(prev);
        const size_t colon = path.find(':');
        static const char kTail[] = "extra.rsc";
        const size_t n = sizeof(kTail) - 1;
        if (colon == std::string::npos || colon < n || path.compare(colon - n, n, kTail) != 0) {
            continue;
        }
        // "dialog\newlimitstringtableextra.rsc:gamedialogs" -> "dialog/newlimitstringtable.rsc:gamedialogs"
        std::string basePath = path.substr(0, colon - n) + ".rsc" + path.substr(colon);
        for (char& c : basePath) {
            if (c == '\\') {
                c = '/';
            }
        }
        const ::Object::External* found = factory->FindOrLoad(System::Filename(basePath.c_str()));
        if (!::Object::IsDerivedFromNullSafe(found, tid) || found == prev ||
                s_swappedTables.count(found) != 0) {
            continue;
        }
        UI::StringTable* base = const_cast<UI::StringTable*>(static_cast<const UI::StringTable*>(found));
        const UI::StringTable* twin = static_cast<const UI::StringTable*>(prev);
        s_swappedTables.insert(found);
        ++tables;
        for (int32_t i = 0; i < twin->GetCount(); ++i) {
            const UI::StringTable::TextEntry& entry = twin->_entries._data[i];
            const int32_t at = base->GetIndexFromName(entry.name);
            if (at < 0 || at >= base->GetCount()) {
                continue;
            }
            TextSwaps().push_back({ base, at, base->_entries._data[at].text });
            base->_entries._data[at].text = entry.text;
            ++texts;
        }
    }
    if (tables > 0) {
        XLOG("[ExtraLimits] %d string table(s) read their Extra set (%d text(s))\n", tables, texts);
    }
}

static void RestoreStringSets() {
    std::vector<TextSwap>& swaps = TextSwaps();
    if (swaps.empty()) {
        s_swappedTables.clear();
        return;
    }
    const std::unordered_set<const void*> live = LiveOfType(UI::StringTable::TypeId());
    for (size_t i = swaps.size(); i-- > 0;) {
        const TextSwap& t = swaps[i];
        if (live.count(t.table) != 0 && t.index < t.table->GetCount()) {
            t.table->_entries._data[t.index].text = t.original;
        }
    }
    swaps.clear();
    s_swappedTables.clear();
}

// ---- the sprite sheet sets (SPIKE) ------------------------------------------------------------------------
// As the string tables: a mod ships `<dir>/<File>.rsc` (a sprite sheet the dialogs name) and
// `<dir>/<File>Extra.rsc`. While the row is on, the two sheets trade contents (the sprite table, the
// material, the texture's name and size), so every dialog that names the first draws the second's art;
// they trade back when the row goes off or the game ends. A sprite is looked up by name when an element is
// made and the index kept, so this must be done before the windows are made, and the two sheets must list
// the same names in the same order: a pair that does not is left alone (and said).
static std::vector<std::pair<UI::SpriteSheet*, UI::SpriteSheet*>> s_sheetSwaps;
static std::unordered_set<const void*> s_swappedSheets;

static void SwapSheetContents(UI::SpriteSheet* a, UI::SpriteSheet* b) {
    unsigned char tmp[sizeof(a->m_sprites)];
    std::memcpy(tmp, &a->m_sprites, sizeof(tmp));
    std::memcpy(&a->m_sprites, &b->m_sprites, sizeof(tmp));
    std::memcpy(&b->m_sprites, tmp, sizeof(tmp));
    std::swap(a->m_materialInstance, b->m_materialInstance);
    std::swap(a->m_textureName, b->m_textureName);
    std::swap(a->m_groupName, b->m_groupName);
    std::swap(a->m_imageWidth, b->m_imageWidth);
    std::swap(a->m_imageHeight, b->m_imageHeight);
    std::swap(a->m_padForFiltering, b->m_padForFiltering);
}

static bool SameSpriteNames(const UI::SpriteSheet* a, const UI::SpriteSheet* b) {
    if (a->GetSpriteCount() != b->GetSpriteCount()) {
        return false;
    }
    for (int32_t i = 0; i < a->GetSpriteCount(); ++i) {
        if (!(a->m_sprites._data[i].name == b->m_sprites._data[i].name)) {
            return false;
        }
    }
    return true;
}

static void ApplySheetSets() {
    ::Object::ExternalFactory* factory = ::Object::ExternalFactory::_singleton;
    if (factory == nullptr) {
        return;
    }
    const uint32_t tid = UI::SpriteSheet::TypeId();
    const ::Object::External* prev = nullptr;
    int guard = 0;
    int swapped = 0;
    while ((prev = factory->FindNext(tid, prev)) != nullptr && guard++ < 50000) {
        if (!::Object::IsDerivedFromNullSafe(prev, tid)) {
            continue;
        }
        const std::string path = PathOf(prev);
        const size_t colon = path.find(':');
        const std::string file = colon == std::string::npos ? path : path.substr(0, colon);
        static const char kTail[] = "extra.rsc";
        const size_t n = sizeof(kTail) - 1;
        if (file.size() < n || file.compare(file.size() - n, n, kTail) != 0) {
            continue;
        }
        std::string basePath = file.substr(0, file.size() - n) + ".rsc" +
            (colon == std::string::npos ? std::string() : path.substr(colon));
        for (char& c : basePath) {
            if (c == '\\') {
                c = '/';
            }
        }
        const ::Object::External* found = factory->FindOrLoad(System::Filename(basePath.c_str()));
        if (!::Object::IsDerivedFromNullSafe(found, tid) || found == prev ||
                s_swappedSheets.count(found) != 0 || s_swappedSheets.count(prev) != 0) {
            continue;
        }
        UI::SpriteSheet* base = const_cast<UI::SpriteSheet*>(static_cast<const UI::SpriteSheet*>(found));
        UI::SpriteSheet* twin = const_cast<UI::SpriteSheet*>(static_cast<const UI::SpriteSheet*>(prev));
        s_swappedSheets.insert(found);
        s_swappedSheets.insert(prev);
        if (!SameSpriteNames(base, twin)) {
            XLOG("[ExtraLimits] %s and its Extra sheet do not list the same sprites: left as it is\n",
                basePath.c_str());
            continue;
        }
        SwapSheetContents(base, twin);
        s_sheetSwaps.emplace_back(base, twin);
        ++swapped;
    }
    if (swapped > 0) {
        XLOG("[ExtraLimits] %d sprite sheet(s) read their Extra set\n", swapped);
    }
}

static void RestoreSheetSets() {
    if (!s_sheetSwaps.empty()) {
        const std::unordered_set<const void*> live = LiveOfType(UI::SpriteSheet::TypeId());
        for (const auto& pair : s_sheetSwaps) {
            if (live.count(pair.first) != 0 && live.count(pair.second) != 0) {
                SwapSheetContents(pair.first, pair.second);
            }
        }
    }
    s_sheetSwaps.clear();
    s_swappedSheets.clear();
}

void ApplyNames() {
    ::Object::ExternalFactory* factory = ::Object::ExternalFactory::_singleton;
    if (factory == nullptr) {
        return;
    }
    // the rows' texts are the string table's own; only the Graphs combo is rebuilt from them
    ApplyGraphNames(factory);
}

}  // namespace

uint32_t GraphKey() {
    return g_ready ? s_graphKey : 0u;
}

const std::vector<GraphEntry>& GraphEntries() {
    static const std::vector<GraphEntry> none;
    return g_ready ? s_graphEntries : none;
}

const std::string& RealGraphName(int slot) {
    static const std::string none;
    return g_ready && slot >= 0 && slot < kFirstOrdinal - kFirstRealOrdinal ? s_realGraphName[slot] : none;
}

bool MerchantMatches(const ::TradeMerchant* merchant, MerchantMask which, uint32_t mask,
    const ::RawMaterialDescription* material) {
    if (material == nullptr) {
        return false;
    }
    // retail's test
    if (!g_ready || merchant == nullptr || s_merchantSide.empty()) {
        return (mask & material->_flags) != 0;
    }
    const auto it = s_merchantSide.find(merchant);
    if (it == s_merchantSide.end()) {
        return (mask & material->_flags) != 0;
    }
    const MerchantSide& ms = it->second;
    const bool isSell = which == MerchantMask::Sell, isWant = which == MerchantMask::Want;
    const uint32_t drop = isSell ? ms.dropSell : isWant ? ms.dropWant : ms.dropBuy;
    const uint32_t real = isSell ? ms.realSell : isWant ? ms.realWant : ms.realBuy;
    // retail's test on the table-edited mask: bits dropped first, added bits win
    if ((((mask & ~drop) | real) & material->_flags) != 0) {
        return true;
    }
    const uint32_t side = isSell ? ms.sell : isWant ? ms.want : ms.buy;
    return side != 0 && (side & ExtraFlags::MaterialExt(material)) != 0;
}

const MarketPlan* MarketPlanOf(const ::MarketDescription* desc) {
    if (!g_ready || s_marketExtras.empty()) {
        return nullptr;
    }
    const auto it = s_marketExtras.find(desc);
    return it == s_marketExtras.end() ? nullptr : &it->second;
}

bool OrderMatches(uint32_t orderMask, const ::RawMaterialDescription* material) {
    if (material == nullptr) {
        return false;
    }
    // retail's test
    if (!IsExtraGroup(orderMask)) {
        return (material->_flags & orderMask) != 0;
    }
    return g_ready && ((ExtraFlags::MaterialExt(material) >> ExtraGroupCategory(orderMask)) & 1u) != 0;
}

void RecordStats(int sample) {
    if (!g_ready) {
        return;
    }
    GameUpdateLoop* game = GameUpdateLoop::_singleton;
    CitizenBehavior* town = game != nullptr ? game->m_citizenList : nullptr;
    if (town == nullptr || town->professionResources._data == nullptr
            || town->professionResources._size < kLedgerSize) {
        return;
    }
    int32_t stock[kCategories];
    for (int c = 0; c < kCategories; ++c) {
        stock[c] = town->professionResources._data[kFirstOrdinal + c].currentCount;
    }
    RecordHistory(sample, stock);
}

int OrdinalOfMaterial(const void* desc) {
    if (!g_ready || desc == nullptr) {
        return -1;
    }
    const auto hit = s_material.find(desc);
    if (hit != s_material.end()) {
        return hit->second;
    }
    const RawMaterialDescription* material = static_cast<const RawMaterialDescription*>(desc);
    int ordinal = -1;
    if (ExtraFlags::g_on) {
        // its CustomN flag counts as category CustomN
        const int c = CategoryOfSideMask(ExtraFlags::MaterialExt(material));
        if (c >= 0) {
            ordinal = kFirstOrdinal + c;
        }
    } else {
        return -1;  // the flags are not read yet: ask again, do not cache
    }
    s_material.emplace(desc, ordinal);
    return ordinal;
}

// The names a workshop's own limit spinner config can have after the colon of its path:
// "resourcelimitconfig", "resourcelimitconfig2", and MegaMod's "resourceLimit2Config" for a second spinner
// (the digit before "config": the Bee Keeper's Custom7 spinner).
static bool IsWorkshopLimitConfig(const std::string& path, size_t colon) {
    static const char kHead[] = ":resourcelimit";
    static const size_t kHeadLen = sizeof(kHead) - 1;
    if (path.compare(colon, kHeadLen, kHead) != 0) {
        return false;
    }
    size_t i = colon + kHeadLen;
    while (i < path.size() && std::isdigit(static_cast<unsigned char>(path[i]))) {
        ++i;
    }
    return path.compare(i, 6, "config") == 0;
}

int RowIndex(const ::Object::External* row, int configured) {
    if (row == nullptr) {
        return configured;
    }
    {  // a limit spinner's own `_resourceLimit` line (bacc /extraflags): the category its author named for it
        std::vector<std::pair<std::string, std::string>> entries;
        ObjectEntries::Of(row, entries);
        for (const auto& en : entries) {
            if (en.first != "_resourceLimit") {
                continue;
            }
            const int named = LimitOrdinalFromName(en.second);
            if (named >= 0) {
                return g_ready ? named : configured;
            }
        }
    }
    const std::string path = PathOf(row);
    const int ordinal = OrdinalOfRowName(path);
    if (ordinal < 0) {
        // A workshop's own limit spinner ("Template/X.rsc:resourcelimitconfig", "...config2",
        // "...resourcelimit2config") follows the category its gated recipes use in place of the limit the
        // spinner was compiled with.
        const size_t colon = path.find(':');
        if (g_ready && colon != std::string::npos && IsWorkshopLimitConfig(path, colon)) {
            for (const Patched& p : s_patched) {
                if (p.path != path.substr(0, colon) + ":consumeproduce" || p.desc->_recipes == nullptr) {
                    continue;
                }
                // The spinner follows a recipe's new category only when none of the recipes it was compiled
                // for is left on the original one: a Deer Butcher whose tallow went to Animal By-products
                // still makes venison cuts and sausages on Food, and its spinner stays the Food limit (as in
                // MegaMod) instead of flipping to the one recipe that moved.
                int follow = -1;
                bool stays = false;
                bool compiledFor = false;   // some recipe was compiled with this spinner's category
                int moved = -1;             // the one category the recipes compiled for other limits moved to
                bool manyMoved = false;
                for (size_t i = 0; i < p.original.size() && static_cast<int>(i) < p.desc->_recipeCount; ++i) {
                    if (static_cast<int>(p.original[i]) != configured) {
                        const int now = static_cast<int>(p.desc->_recipes[i].materialType);
                        if (now != static_cast<int>(p.original[i])) {
                            if (moved < 0) {
                                moved = now;
                            }
                            else if (moved != now) {
                                manyMoved = true;
                            }
                        }
                        continue;
                    }
                    compiledFor = true;
                    if (p.desc->_recipes[i].materialType == p.original[i]) {
                        stays = true;
                    } else if (follow < 0) {
                        follow = static_cast<int>(p.desc->_recipes[i].materialType);
                    }
                }
                if (!stays && follow >= 0) {
                    return follow;
                }
                // A spinner for a retail category no recipe was compiled with (the Village Bee Shelter's
                // third spinner is Custom7, the old beeswax category, while its beeswax recipe was compiled
                // as Food): it follows the one category the building's other recipes were moved to, when
                // there is exactly one.
                if (!compiledFor && !manyMoved && moved >= 0 && configured >= kFirstRealOrdinal
                        && configured < kFirstOrdinal) {
                    return moved;
                }
            }
        }
        // A limit spinner of a building that holds its own limit (a forester, hunter, fishing dock, herbalist
        // and so on) follows the row that limit was moved to (PatchLimitFields), when the building's limit
        // and the spinner were compiled with the same one: both then name one category.
        if (g_ready && colon != std::string::npos && IsWorkshopLimitConfig(path, colon)) {
            const std::string file = path.substr(0, colon);
            for (const LimitFieldPatch& p : s_limitPatched) {
                const std::string own = PathOf(p.desc);
                const size_t ownColon = own.find(':');
                if (p.original == static_cast<uint32_t>(configured) && ownColon != std::string::npos &&
                        own.compare(0, ownColon, file) == 0 && ownColon == colon) {
                    return static_cast<int>(*p.field);
                }
            }
        }
        return configured;
    }
    return g_ready ? ordinal : -1;
}

int32_t StockOf(int category) {
    if (!g_ready || category < 0 || category >= kCategories) {
        return 0;
    }
    GameUpdateLoop* game = GameUpdateLoop::_singleton;
    CitizenBehavior* town = game != nullptr ? game->m_citizenList : nullptr;
    if (town == nullptr || town->professionResources._data == nullptr) {
        return 0;
    }
    if (town->professionResources._size < kLedgerSize) {
        return 0;
    }
    return town->professionResources._data[kFirstOrdinal + category].currentCount;
}

// ---- the town hall dialogs' Limits table ------------------------------------------------------------------
// Every town hall dialog file (MegaMod has about 45: Dialog/TownHall.rsc, FBTownHall.rsc, ...) lays its
// Limits tab out as one table whose cells are the groups limit0 .. limit20, one per row. Only the UI mod's
// Dialog/TownHall.rsc also has limit21 .. limit41. For each other such table (21 cells named limit0 ..
// limit20 and 21 rows) this appends 21 cells, in rows 21 .. 41, that use the UI mod's groups, so the window
// has somewhere to put the extra rows (AddTownHallRows). RestoreTownHallTables takes them off when the row
// goes off or the game ends.
struct TablePatch {
    UI::TableDescription* desc;
    int                   cells;   // the table's own cell count
    int                   rows;    // its own row count
};
static std::vector<TablePatch> s_tablePatches;

static bool EndsWith(const std::string& s, const std::string& tail) {
    return s.size() >= tail.size() && s.compare(s.size() - tail.size(), tail.size(), tail) == 0;
}

// Resource paths come back in the case the package stored them: a mod compiled by the retail tool keeps
// the source's case ("Dialog/StatusBar.rsc:tableSmall"), MegaMod's are all lower case
// ("dialog\statusbar.rsc:tablesmall"). A name that is looked for in a path is compared without regard to
// case.
static std::string LowerCase(std::string s) {
    for (char& c : s) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
}

static bool EndsWithNoCase(const std::string& s, const std::string& tail) {
    return EndsWith(LowerCase(s), LowerCase(tail));
}

static void RestoreTownHallTables() {
    std::unordered_set<const void*> live;
    if (!s_tablePatches.empty()) {
        live = LiveOfType(UI::TableDescription::TypeId());
    }
    for (const TablePatch& p : s_tablePatches) {
        if (live.count(p.desc) == 0) {
            continue;   // the description is gone with its resources: nothing to put back
        }
        p.desc->_rowCount = p.rows;
        ::rtcoll::RtColl_ArraySetSize_1800799a0(&p.desc->_cells, p.cells);
    }
    s_tablePatches.clear();
}

// The Limits window's table (the UI mod's Template/UtilityLimits.rsc:limitTable) has two columns: the
// groups limit0 .. limit20 each once, as cells with a row and a column of 0 or 1. The extra groups
// limit21 .. limit41 of the same file go after them, in the order the UI mod lays them out: group
// limit<11+i> is cell i, cell 0 is (column 1, row 5) and cell i >= 1 is column (i-1)%2, row 6+(i-1)/2.
// True when the table was extended.
static bool ExtendTwoColumnTable(UI::TableDescription* table, ::Object::ExternalFactory* factory,
                                 const std::string& prefix) {
    if (table->_columnCount != 2) {
        return false;
    }
    bool seen[kFirstOrdinal] = {};
    for (int32_t i = 0; i < table->_cells._size; ++i) {
        const UI::TableDescription::Cell& cell = table->_cells._data[i];
        if (cell.desc == nullptr || cell.column < 0 || cell.column > 1 || cell.row < 0) {
            return false;
        }
        const std::string p = PathOf(cell.desc);
        if (p.compare(0, prefix.size() + 5, prefix + "limit") != 0) {
            return false;
        }
        const int k = std::atoi(p.c_str() + prefix.size() + 5);
        if (k < 0 || k >= kFirstOrdinal || seen[k] || p != prefix + "limit" + std::to_string(k)) {
            return false;   // a group beyond limit20 (already extended), or a repeat
        }
        seen[k] = true;
    }
    for (int k = 0; k < kFirstOrdinal; ++k) {
        if (!seen[k]) {
            return false;
        }
    }
    UI::ElementDescription* extra[kCategories];
    for (int c = 0; c < kCategories; ++c) {
        const std::string path = prefix + "limit" + std::to_string(kFirstOrdinal + c);
        const ::Object::External* e = factory->FindOrLoad(System::Filename(path.c_str()));
        if (!::Object::IsDerivedFromNullSafe(e, UI::ElementDescription::TypeId())) {
            return false;   // this file has no extra groups
        }
        extra[c] = const_cast<UI::ElementDescription*>(static_cast<const UI::ElementDescription*>(e));
    }
    const int cells = table->_cells._size;
    const int rows = table->_rowCount;
    ::rtcoll::RtColl_ArraySetSize_1800799a0(&table->_cells, cells + kCategories);
    int height = rows;
    for (int c = 0; c < kCategories; ++c) {
        const int i = (kFirstOrdinal - kFirstRealOrdinal) + c;
        UI::TableDescription::Cell& cell = table->_cells._data[cells + c];
        cell.column = i == 0 ? 1 : (i - 1) % 2;
        cell.row = i == 0 ? 5 : 6 + (i - 1) / 2;
        cell.desc = extra[c];
        height = std::max<int>(height, cell.row + 1);
    }
    table->_rowCount = height;
    s_tablePatches.push_back({ table, cells, rows });
    return true;
}

// The small Status Bar's table (the UI mod's Dialog/StatusBar.rsc:tableSmall, three columns) lists the
// retail and Custom numbers; the extra numbers are the groups groupExtraLimit1 .. 21 of the same file,
// three to a row, below its last row.
static bool ExtendSmallStatusTable(UI::TableDescription* table, ::Object::ExternalFactory* factory,
                                   const std::string& prefix) {
    if (table->_columnCount != 3) {
        return false;
    }
    for (int32_t i = 0; i < table->_cells._size; ++i) {
        const UI::TableDescription::Cell& cell = table->_cells._data[i];
        if (cell.desc != nullptr && LowerCase(PathOf(cell.desc)) == LowerCase(prefix + "groupExtraLimit1")) {
            return false;   // already holds them
        }
    }
    UI::ElementDescription* extra[kCategories];
    for (int c = 0; c < kCategories; ++c) {
        const std::string path = prefix + "groupExtraLimit" + std::to_string(c + 1);
        const ::Object::External* e = factory->FindOrLoad(System::Filename(path.c_str()));
        if (!::Object::IsDerivedFromNullSafe(e, UI::ElementDescription::TypeId())) {
            return false;
        }
        extra[c] = const_cast<UI::ElementDescription*>(static_cast<const UI::ElementDescription*>(e));
    }
    const int cells = table->_cells._size;
    const int rows = table->_rowCount;
    ::rtcoll::RtColl_ArraySetSize_1800799a0(&table->_cells, cells + kCategories);
    for (int c = 0; c < kCategories; ++c) {
        UI::TableDescription::Cell& cell = table->_cells._data[cells + c];
        cell.column = c % 3;
        cell.row = rows + c / 3;
        cell.desc = extra[c];
    }
    table->_rowCount = rows + (kCategories + 2) / 3;
    s_tablePatches.push_back({ table, cells, rows });
    return true;
}

static void ExtendTownHallTables() {
    ::Object::ExternalFactory* factory = ::Object::ExternalFactory::_singleton;
    if (factory == nullptr) {
        return;
    }
    UI::ElementDescription* extra[kCategories];
    for (int c = 0; c < kCategories; ++c) {
        const std::string path = "Dialog/TownHall.rsc:limit" + std::to_string(kFirstOrdinal + c);
        const ::Object::External* e = factory->FindOrLoad(System::Filename(path.c_str()));
        // no UI mod: nothing to add
        if (!::Object::IsDerivedFromNullSafe(e, UI::ElementDescription::TypeId())) {
            return;
        }
        extra[c] = const_cast<UI::ElementDescription*>(static_cast<const UI::ElementDescription*>(e));
    }
    const uint32_t tid = UI::TableDescription::TypeId();
    const ::Object::External* prev = nullptr;
    int guard = 0;
    int patched = 0;
    while ((prev = factory->FindNext(tid, prev)) != nullptr && guard++ < 50000) {
        if (!::Object::IsDerivedFromNullSafe(prev, tid)) {
            continue;
        }
        UI::TableDescription* table =
            const_cast<UI::TableDescription*>(static_cast<const UI::TableDescription*>(prev));
        bool done = false;
        for (const TablePatch& p : s_tablePatches) {
            done = done || p.desc == table;
        }
        if (done) {
            continue;
        }
        {
            const std::string tp = PathOf(table);
            if (EndsWithNoCase(tp, ":tableSmall")) {
                if (ExtendSmallStatusTable(table, factory, tp.substr(0, tp.size() - 10))) {
                    XLOG("[ExtraLimits] %s: %d extra number(s) added to the small Status Bar\n",
                         tp.c_str(), kCategories);
                } else {
                    XLOG("[ExtraLimits] %s: the small Status Bar's table was not extended "
                         "(%d column(s), %d cell(s))\n",
                         tp.c_str(), static_cast<int>(table->_columnCount),
                         static_cast<int>(table->_cells._size));
                }
                continue;
            }
        }
        bool looksLimits = false;   // a table that holds a group limit0 is a town hall Limits table
        for (int32_t i = 0; i < table->_cells._size && !looksLimits; ++i)
            looksLimits = table->_cells._data[i].desc != nullptr
                && EndsWith(PathOf(table->_cells._data[i].desc), ":limit0");
        if (!looksLimits) {
            continue;
        }
        // The table holds the groups limit0 .. limit<N-1> (column 0, row k = limit k; N = 21 in most, fewer
        // in a reduced window) and, for the number columns, cells with row -1 (they repeat down every row); a
        // table whose height is under N hides the last groups. Any other cell, or no limit group, means
        // another layout. The extra groups go in the rows after the N.
        for (int32_t i = 0; i < table->_cells._size; ++i) {
            const std::string p = table->_cells._data[i].desc != nullptr
                ? PathOf(table->_cells._data[i].desc)
                : std::string();
            if (EndsWith(p, ":limit0")) {
                if (ExtendTwoColumnTable(table, factory, p.substr(0, p.size() - 6))) {
                    ++patched;
                    looksLimits = false;
                }
                break;
            }
        }
        if (!looksLimits) {
            continue;
        }
        bool layout = table->_rowCount >= 1 && table->_rowCount <= kFirstOrdinal;
        bool seen[kFirstOrdinal] = {};
        int limitCells = 0;
        for (int32_t i = 0; i < table->_cells._size && layout; ++i) {
            const UI::TableDescription::Cell& cell = table->_cells._data[i];
            if (cell.desc != nullptr && cell.column == 0 && cell.row >= 0 && cell.row < kFirstOrdinal &&
                EndsWith(PathOf(cell.desc), ":limit" + std::to_string(cell.row))) {
                layout = !seen[cell.row];
                seen[cell.row] = true;
                ++limitCells;
            } else {
                layout = cell.row < 0;
            }
        }
        // the groups are limit0 .. limit<N-1>, none missing
        for (int k = 0; k < limitCells && layout; ++k) {
            layout = seen[k];
        }
        layout = layout && limitCells >= 1;
        if (!layout) {
            static std::vector<const void*> told;   // one line for each table that is left alone
            bool known = false;
            for (const void* t : told) {
                known = known || t == table;
            }
            if (!known) {
                told.push_back(table);
                XLOG("[ExtraLimits] %s: a Limits table with %d row(s) and %d cell(s) is left alone "
                     "(not the groups limit0 .. limit<N-1> and number cells)\n",
                     PathOf(table).c_str(), static_cast<int>(table->_rowCount),
                     static_cast<int>(table->_cells._size));
            }
            continue;
        }
        const int cells = table->_cells._size;
        const int rows = table->_rowCount;
        ::rtcoll::RtColl_ArraySetSize_1800799a0(&table->_cells, cells + kCategories);
        for (int c = 0; c < kCategories; ++c) {
            UI::TableDescription::Cell& cell = table->_cells._data[cells + c];
            cell.column = 0;
            cell.row = limitCells + c;
            cell.desc = extra[c];
        }
        table->_rowCount = limitCells + kCategories;
        s_tablePatches.push_back({ table, cells, rows });
        ++patched;
    }
    if (patched > 0) {
        XLOG("[ExtraLimits] %d town hall dialog(s) got room for the extra limit rows\n", patched);
    }
}

// A town hall window lists the Limits tab's rows in its own template (`_controllers`: one ResourceLimitUI per
// row, inserted at the group limit<N> of Dialog/TownHall.rsc:tabs). A template that was written before the
// extra categories names none of the 21 extra rows, so its Limits tab has the groups limit21 .. limit41 (the
// UI mod's Dialog/TownHall.rsc) and nothing in them. Called at the end of TownHallUI::OnCreated: each extra
// row the window does not list itself is added with the UI mod's row (resourceLimitExtraLimit<N>) and config
// (resourceLimitConfigCustom<N+9>) -- the pair the UI mod's own Template/TownHall.rsc lists. Nothing is added
// without the UI mod (its row, its config or its group missing), and a row the template lists, or an earlier
// call added, is left alone.
void AddTownHallRows(UI::DialogController* owner) {
    if (!g_ready || owner == nullptr || owner->_dialog == nullptr || owner->_container == nullptr) {
        return;
    }
    ::Object::ExternalFactory* factory = ::Object::ExternalFactory::_singleton;
    if (factory == nullptr) {
        return;
    }
    UI::DialogInstance* dialog = owner->_dialog;
    const UI::Dialog* listed = dialog->_dialog;
    int added = 0;
    // Custom0..9 first (a template written without the last two, Custom8 and Custom9, hides them), and after
    // them the 21 extra rows.
    for (int i = 0; i < kFirstName + kCategories; ++i) {
        const bool real = i < kFirstName;
        const std::string row =
            real ? "Dialog/TownHall.rsc:resourceLimitCustom" + std::to_string(i)
                 : "Dialog/TownHall.rsc:resourceLimitExtraLimit" + std::to_string(i - kFirstName + 1);
        const std::string config = "Dialog/TownHall.rsc:resourceLimitConfigCustom" + std::to_string(i);
        const ::Object::External* element = factory->FindOrLoad(System::Filename(row.c_str()));
        const ::Object::External* cfg = factory->FindOrLoad(System::Filename(config.c_str()));
        if (!::Object::IsDerivedFromNullSafe(element, UI::ElementDescription::TypeId())) {
            continue;
        }
        if (!::Object::IsDerivedFromNullSafe(cfg, UI::DialogControllerConfig::TypeId())) {
            continue;
        }
        bool present = false;
        if (listed != nullptr)
            for (int32_t i = 0; i < listed->_controllerConfigs._size && !present; ++i)
                present = listed->_controllerConfigs[i]._config == cfg;
        for (int32_t i = 0; i < dialog->_controllers._size && !present; ++i) {
            UI::DialogController* have = dialog->_controllers._data[i];
            present = have != nullptr && have->_config.Get() == cfg;
        }
        if (present) {
            continue;
        }
        const std::string group = "limit" + std::to_string(real ? kFirstRealOrdinal + i
            : kFirstOrdinal + (i - kFirstName));
        UI::Element* slot = owner->_container->FindElement(System::String(group.c_str())).Get();
        if (!::Object::IsDerivedFromNullSafe(slot, UI::GroupElement::TypeId())) {
            continue;
        }
        auto* controllerConfig = const_cast<UI::DialogControllerConfig*>(
            static_cast<const UI::DialogControllerConfig*>(cfg));
        auto* elementDesc = const_cast<UI::ElementDescription*>(
            static_cast<const UI::ElementDescription*>(element));
        dialog->AddController(ResourceLimitUI::TypeId(), owner->_dataSource,
                              ::Object::ExternalPtr<UI::DialogControllerConfig>(controllerConfig),
                              ::Object::ExternalPtr<UI::ElementDescription>(elementDesc),
                              System::String(group.c_str()));
        ++added;
    }
    if (added > 0) {
        XLOG("[ExtraLimits] %d extra limit row(s) added to a town hall window\n", added);
    }
}

// The same for a window the game builds from a UIDescription (the toolbar's Limits window): called at the
// end of UIDescription::AddControllers. A window without the group limit<kFirstOrdinal> is no Limits
// window and gets nothing.
void AddLimitsWindowRows(UI::DialogInstance* dialog, ::Object::Base* dataSource) {
    if (!g_ready || dialog == nullptr) {
        return;
    }
    ::Object::ExternalFactory* factory = ::Object::ExternalFactory::_singleton;
    if (factory == nullptr) {
        return;
    }
    const std::string firstGroup = "limit" + std::to_string(kFirstOrdinal);
    if (dialog->FindElement(System::String(firstGroup.c_str())).Get() == nullptr) {
        return;
    }
    int added = 0;
    for (int n = 1; n <= kCategories; ++n) {
        const std::string row = "Dialog/TownHall.rsc:resourceLimitExtraLimit" + std::to_string(n);
        const std::string config = "Dialog/TownHall.rsc:resourceLimitConfigCustom" + std::to_string(n + 9);
        const ::Object::External* element = factory->FindOrLoad(System::Filename(row.c_str()));
        const ::Object::External* cfg = factory->FindOrLoad(System::Filename(config.c_str()));
        if (!::Object::IsDerivedFromNullSafe(element, UI::ElementDescription::TypeId()) ||
            !::Object::IsDerivedFromNullSafe(cfg, UI::DialogControllerConfig::TypeId())) {
            continue;
        }
        bool present = false;
        for (int32_t i = 0; i < dialog->_controllers._size && !present; ++i) {
            UI::DialogController* have = dialog->_controllers._data[i];
            present = have != nullptr && have->_config.Get() == cfg;
        }
        if (present) {
            continue;
        }
        const std::string group = "limit" + std::to_string(kFirstOrdinal + n - 1);
        UI::Element* slot = dialog->FindElement(System::String(group.c_str())).Get();
        if (!::Object::IsDerivedFromNullSafe(slot, UI::GroupElement::TypeId())) {
            continue;
        }
        dialog->AddController(ResourceLimitUI::TypeId(), dataSource,
                              ::Object::ExternalPtr<UI::DialogControllerConfig>(
                                  const_cast<UI::DialogControllerConfig*>(
                                      static_cast<const UI::DialogControllerConfig*>(cfg))),
                              ::Object::ExternalPtr<UI::ElementDescription>(
                                  const_cast<UI::ElementDescription*>(
                                      static_cast<const UI::ElementDescription*>(element))),
                              System::String(group.c_str()));
        ++added;
    }
    if (added > 0) {
        XLOG("[ExtraLimits] %d extra limit row(s) added to a Limits window\n", added);
    }
}

void StatusBarExtras(UI::DialogController* owner, bool hasExtraNumbers) {
    if (!hasExtraNumbers || owner == nullptr || owner->_container == nullptr) {
        return;
    }
    UI::Element* extras = owner->_container->FindElement(System::String("tableExtraStats")).Get();
    if (extras != nullptr) {
        extras->Hide(!Ext::Ext().extra_flags_limits);
    }
}

void StyleWorkshopRow(UI::Element* row, int category) {
    if (row == nullptr || category < 0 || category >= kCategories) {
        return;
    }
    // the row's one label (labelLimit, labelLimit2 ...)
    UI::Element* found = row->FindElementType(UI::LabelElement::TypeId()).Get();
    if (found == nullptr || !::Object::IsDerivedFromNullSafe(found, UI::LabelElement::TypeId())) {
        return;
    }
    UI::LabelElement* label = static_cast<UI::LabelElement*>(found);
    // The text is the Limits window's own, from the UI mod's string table (Custom<N>LimitShort).
    ::Object::ExternalFactory* factory = ::Object::ExternalFactory::_singleton;
    const ::Object::External* e = factory != nullptr ? factory->FindOrLoad(System::Filename(kGameDialogs))
        : nullptr;
    if (::Object::IsDerivedFromNullSafe(e, UI::StringTable::TypeId())) {
        UI::StringTable* table = const_cast<UI::StringTable*>(static_cast<const UI::StringTable*>(e));
        UI::String shown(::Object::ExternalPtr<UI::StringTable>(table),
            System::String((CategoryName(category) + "LimitShort").c_str()));
        label->SetText(&shown);
    }
    // The icon is the slot's own (a sprite named LimitCustom<N> in the UI mod's limit sheet, as the Limits
    // window's rows use); a slot with none wears slot 7's icon from the limit sheet (LimitCustom7 in the UI
    // mod's sheet, LimitMisc in the kit's own).
    struct Pick {
        const char* sheet;
        std::string sprite;
    };
    const Pick picks[] = { { kLimitSheet, SlotSprite(kFirstName + category) },
                           { kLimitSheet, "LimitCustom7" },
                           { kLimitSheet, "LimitMisc" } };
    for (const Pick& pick : picks) {
        const ::Object::External* sheet = factory != nullptr
            ? factory->FindOrLoad(System::Filename(pick.sheet)) : nullptr;
        if (!::Object::IsDerivedFromNullSafe(sheet, UI::SpriteSheet::TypeId())) {
            continue;
        }
        auto* sheetPtr = const_cast<UI::SpriteSheet*>(static_cast<const UI::SpriteSheet*>(sheet));
        UI::Sprite icon(::Object::ExternalPtr<UI::SpriteSheet>(sheetPtr),
                        System::String(pick.sprite.c_str()));
        if (icon.spriteIndex < 0) {
            continue;
        }
        label->SetSprite(&icon);
        break;
    }
}

void StyleWorkshopRowReal(UI::Element* row, int slot) {
    if (row == nullptr || slot < 0 || slot >= kFirstOrdinal - kFirstRealOrdinal) {
        return;
    }
    ::Object::ExternalFactory* factory = ::Object::ExternalFactory::_singleton;
    if (factory == nullptr) {
        return;
    }
    // The UI mod's slot sheet names these slots; the kit's own sheet and a mod without the master layout have
    // no such sprite, and then the row keeps the label (text and icon) its workshop was compiled with.
    const std::string name = "Custom" + std::to_string(slot);
    const ::Object::External* sheet = factory->FindOrLoad(System::Filename(kLimitSheet));
    if (!::Object::IsDerivedFromNullSafe(sheet, UI::SpriteSheet::TypeId())) {
        return;
    }
    auto* sheetPtr = const_cast<UI::SpriteSheet*>(static_cast<const UI::SpriteSheet*>(sheet));
    UI::Sprite icon(::Object::ExternalPtr<UI::SpriteSheet>(sheetPtr),
                    System::String(SlotSprite(slot).c_str()));
    if (icon.spriteIndex < 0) {
        return;
    }
    const ::Object::External* e = factory->FindOrLoad(System::Filename(kGameDialogs));
    if (!::Object::IsDerivedFromNullSafe(e, UI::StringTable::TypeId())) {
        return;
    }
    UI::Element* found = row->FindElementType(UI::LabelElement::TypeId()).Get();   // the row's one label
    if (found == nullptr || !::Object::IsDerivedFromNullSafe(found, UI::LabelElement::TypeId())) {
        return;
    }
    UI::LabelElement* label = static_cast<UI::LabelElement*>(found);
    UI::StringTable* table = const_cast<UI::StringTable*>(static_cast<const UI::StringTable*>(e));
    UI::String shown(::Object::ExternalPtr<UI::StringTable>(table),
        System::String((name + "LimitShort").c_str()));
    label->SetText(&shown);
    label->SetSprite(&icon);
}

void BeginFrame() {
    const uint32_t epoch = LockEpoch();
    if (epoch != s_epoch) {  // a new game, a load or a reload: other resources, maybe another file
        s_epoch = epoch;
        g_ready = false;
        RestoreRecipes();
        RestoreLimitFields();
        RestoreTradeGroups();
        RestoreTownHallTables();
        RestoreStringSets();
        RestoreSheetSets();
        s_merchantSide.clear();
        s_marketExtras.clear();
        s_material.clear();
        s_loggedMerchants = s_loggedLists = s_loggedMarkets = s_loggedEntries = -1;
        s_framesToScan = 0;
        s_stamp.Reset();
    }
    GameUpdateLoop* game = GameUpdateLoop::_singleton;
    CitizenBehavior* town = game != nullptr ? game->m_citizenList : nullptr;
    if (!Ext::Ext().extra_flags_limits || town == nullptr) {   // class C: the game's locked value
        g_ready = false;
        // Reset() may already have cleared g_ready: the recipes still need their own values
        if (!s_patched.empty()) {
            RestoreRecipes();
        }
        RestoreLimitFields();
        RestoreTradeGroups();
        RestoreTownHallTables();
        RestoreStringSets();
        RestoreSheetSets();
        s_merchantSide.clear();
        s_marketExtras.clear();
        return;
    }
    if (town->professionResources._size < kLedgerSize) {
        GrowLedger(town);
    }
    if (town->professionResources._size < kLedgerSize || town->professionResources._data == nullptr) {
        return;
    }
    if (--s_framesToScan <= 0) {
        s_framesToScan = kRescanFrames;
        if (NewResources(s_stamp)) {   // nothing loaded since the last walk: nothing new to find
            s_material.clear();   // the flags are read as the resources load: look at each good again
            PatchRecipes();
            PatchLimitFields();
            ApplyStringSets();
            ApplySheetSets();
            ApplyNames();
            ExtendTradeGroups();
            ExtendTownHallTables();
            BindTradeMerchants();
            BindMarkets();
        }
    }
    ProfessionResourceEntry* rows = town->professionResources._data;
    const Limits& limits = Current();
    for (int c = 0; c < kCategories; ++c) {
        rows[kFirstOrdinal + c].maxCount = limits.limit[c];
    }
    g_ready = true;
}

}  // namespace ExtraLimits
}  // namespace Ext
