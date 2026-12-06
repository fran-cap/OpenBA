// ============================================================================
// src/ext/farming_info/farming_info_tab.cpp -- ext.farming_info: the Farming tab of the Town Hall window
// ============================================================================
// NOT RETAIL. docs/extensions/handins/FARMINGINFO.md, src/ext/ui/Dialog/FarmingInfoTab.rsc.
// Standalone code, not a retail body: each failed step is logged as [FarmingInfo] and leaves the window as
// the game made it. Built on the pattern of the Storage tab (storage_metrics/townhall_tab.cpp): the tab is
// added with UI::TabElement::AddTab, its list is a one-column table of rows cloned from two templates (a
// section header, a farm type), rebuilt when the list changes and otherwise refreshed in place every
// kRefreshFrames frames while the tab is the one showing. Two Town Hall windows can be open at once, so the
// state is kept per window.
// ============================================================================
#include "ui/TextElement.h"
#include "ui/LabelElement.h"
#include "ui/ButtonElement.h"
#include "ui/TableElement.h"
#include "ui/CheckElement.h"
#include "Dialog/TownHallUI.h"
#include "ui/DialogInstance.h"
#include "ui/TabElement.h"
#include "ui/ElementDescription.h"
#include "ui/Element.h"
#include "ui/Dialog.h"
#include "ui/String.h"
#include "ui/StringTable.h"
#include "ui/Sprite.h"
#include "ui/SpriteSheet.h"
#include "object/External.h"
#include "object/Internal.h"
#include "object/TypeInfo.h"
#include "system/String.h"
#include "system/Filename.h"

#include "Component/ComponentDescription.h"
#include "Component/SelectDescription.h"
#include "Component/NaturalResourceDescription.h"
#include "Component/RawMaterialDescription.h"
#include "Component/FruitDescription.h"
#include "Entity/ComponentEntity.h"
#include "Game/GameUpdateLoop.h"
#include "Game/PlayerToolManager.h"

#include "ext/farming_info/farming_info_tab.h"
#include "ext/farming_info/farming_info.h"
#include "ext/farming_info/farming_info_town.h"
#include "ext/registry.h"
#include "ext/toolbar/toolbar.h"       // OurString: Dialog/ExtensionsStringTable.rsc
#include "ext/ui/find_element.h"

#include <cstdint>
#include <cstdio>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Ext {
namespace FarmingInfo {

namespace {

constexpr const char* kWindowRsc    = "Dialog/ExtensionsWindow.rsc";
constexpr const char* kButtonRsc    = "Dialog/FarmingInfoTab.rsc:buttonFarmingInfoTab";
constexpr const char* kPageRsc      = "Dialog/FarmingInfoTab.rsc:pageFarmingInfo";
constexpr const char* kSectionRsc   = "Dialog/FarmingInfoTab.rsc:ribbonFarmingSectionRow";
constexpr const char* kItemRsc      = "Dialog/FarmingInfoTab.rsc:ribbonFarmingItemRow";
constexpr int kIconSize = 20;   // the picture of a farm type in the list, in pixels, square
constexpr int kRefreshFrames = 30;   // the game's own Town Hall refresh step (TownHallUI::OnUpdate)
constexpr int kNameColumn = 170;     // the width of the name column (FarmingInfoTab.rsc, labelFarmingName)
constexpr int kCellPad = 2;          // the rows' _cellPad (FarmingInfoTab.rsc)

// The section names: keys of Dialog/ExtensionsStringTable.rsc, in the order of the Category enum.
const char* const kSectionKeys[kCategoryCount] = {"FarmingCrops", "FarmingOrchards", "FarmingPastures"};

// One row of the list as last shown. A section row has `type` null and `category` its section.
struct Row {
    const ComponentDescription* type = nullptr;
    int category = kCrop;
    bool owned = false;
    Tally tally;
    bool collapsed = false;   // section rows: the section is folded (its types are not listed)
    int ownedCount = 0;   // section rows: how many of `total` are owned
    int total = 0;
    UI::LabelElement* name = nullptr;
    UI::TextElement* sectionName = nullptr;
    UI::TextElement* foldText = nullptr;
    UI::TextElement* sectionOwned = nullptr;
    UI::TextElement* ownedText = nullptr;
    UI::TextElement* inUse = nullptr;
    UI::TextElement* tiles = nullptr;
    UI::TextElement* items = nullptr;
    UI::Element* go = nullptr;
};

struct Tab {
    UI::TabElement* tabs = nullptr;
    UI::TableElement* table = nullptr;
    UI::Element* check = nullptr;   // the "only the types in my town" check box
    // The game's own Trade Items tab (hidden: this tab replaces it), -1 if not found.
    int32_t retailAgri = -1;
    int32_t index = -1;      // the tab's index in `tabs`
    int frames = 0;
    bool shown = false;
    std::vector<Row> rows;
    // Every farm type the game knows, listed once when the window is made (ListTypes walks all descriptions).
    std::vector<Entry> types;
    // Per type: the field the Go button last went to.
    std::unordered_map<const ComponentDescription*, int> lastVisited;
};

std::unordered_map<const TownHallUI*, Tab> g_tabs;

// The types a "no sprite" line was printed for: once each, not at every row rebuild. Cleared when the first
// Town Hall window of a game is made.
std::unordered_set<const ComponentDescription*> g_toldNoSprite;

// What the player chose, kept while the game runs (not saved): the same for every Town Hall window.
bool g_onlyOwned = false;                 // list only the types the town has (or uses)
bool g_collapsed[kCategoryCount] = {};    // a folded section lists no types

UI::ElementDescription* LoadDescription(const char* path) {
    if (!::Object::ExternalFactory::_singleton) return nullptr;
    const ::Object::External* ext = ::Object::ExternalFactory::_singleton->FindOrLoad(System::Filename(path));
    if (!::Object::IsDerivedFromNullSafe(ext, UI::ElementDescription::TypeId())) {
        std::fprintf(stderr, "[FarmingInfo] %s did not load as an ElementDescription (%p)\n", path,
                     static_cast<const void*>(ext));
        return nullptr;
    }
    return const_cast<UI::ElementDescription*>(static_cast<const UI::ElementDescription*>(ext));
}

const UI::Dialog* LoadDialog(const char* path) {
    if (!::Object::ExternalFactory::_singleton) return nullptr;
    const ::Object::External* ext = ::Object::ExternalFactory::_singleton->FindOrLoad(System::Filename(path));
    if (!::Object::IsDerivedFromNullSafe(ext, UI::Dialog::TypeId())) return nullptr;
    return static_cast<const UI::Dialog*>(ext);
}

std::string OurText(const char* key) {
    const UI::String s = Toolbar::OurString(key);
    if (!s.IsValid()) return std::string();
    const System::String text = s;
    return text._data != nullptr ? std::string(text._data) : std::string();
}

void SetText(UI::TextElement* e, const std::string& text) {
    if (e != nullptr) e->SetParameter(0, System::String(text.c_str()));
}

// Pasture animals whose own sprite names are gray copies of the select icon have the colored picture under
// another name in the same sheet. That name is data: the key "FarmingSprite_<the select's _stringName>" of
// Dialog/ExtensionsStringTable.rsc (MegaMod's Red Friesians: "MilkyCows" and "MilkyCow" are both gray, the
// colored one is "MilkyCowsSmall"), so another mod's animal is one more line there. Empty: none.
std::string SpriteOverrideFor(const System::String& stringName) {
    if (stringName._data == nullptr) return std::string();
    return OurText((std::string("FarmingSprite_") + stringName._data).c_str());
}

// The type's icon and name, as the Town Hall's own Agriculture tab sets them (TownHallUI::UpdateAgriculture).
void SetName(UI::LabelElement* label, const ComponentDescription* type) {
    if (label == nullptr || type == nullptr) return;
    for (int j = 0; j < type->_subDescCount; ++j) {
        ::Object::Base* sub = type->_subDescs[j];
        if (sub == nullptr || !::Object::IsDerivedFromNullSafe(sub, SelectDescription::TypeId())) continue;
        const SelectDescription* select = static_cast<const SelectDescription*>(sub);
        // The picture is the harvested item's (Corn for the corn crop: NaturalResourceDescription::_building
        // is the _rawMaterial the plant gives, whose RawMaterialDescription holds the full-size sprite), else
        // the select sprite the Agriculture tab uses (the crop's own icon).
        UI::SpriteSheet* sheet = select->_spriteSheet;
        System::String spriteName = select->_spriteName;
        // An orchard tree's NaturalResourceDescription always gives Wood (the log), its fruit is in its
        // FruitDescription: that is the item looked for first.
        const FruitDescription* fruit = type->FindDescription<FruitDescription>();
        const NaturalResourceDescription* plant = type->FindDescription<NaturalResourceDescription>();
        const ComponentDescription* item = fruit != nullptr ? fruit->_rawMaterial : nullptr;
        if (item == nullptr && plant != nullptr) item = plant->_building;
        const RawMaterialDescription* raw =
            item != nullptr ? item->FindDescription<RawMaterialDescription>() : nullptr;
        if (raw != nullptr && raw->_spriteSheet != nullptr && raw->_name.GetLength() > 0) {
            sheet = raw->_spriteSheet;
            spriteName = raw->_name;
        }
        // A pasture's animal (the game's Livestock group): the select sprite is a gray icon, but the select's
        // _stringName ("Cows") is also the name of the colored item sprite in the same sheet.
        if (static_cast<int>(select->_group) == kPasture && select->_stringName.GetLength() > 0) {
            spriteName = select->_stringName;
        }
        UI::Sprite sprite(::Object::ExternalPtr<UI::SpriteSheet>(sheet), spriteName);
        if (static_cast<int>(select->_group) == kPasture) {
            const std::string other = SpriteOverrideFor(select->_stringName);
            if (!other.empty()) {
                const UI::Sprite colored(::Object::ExternalPtr<UI::SpriteSheet>(sheet),
                                         System::String(other.c_str()));
                if (colored.spriteIndex >= 0) sprite = colored;
            }
        }
        if (sprite.spriteIndex < 0 && static_cast<int>(select->_group) == kPasture &&
            select->_stringName._data != nullptr) {
            // A mod's sheet may name the sprite in the singular ("Goat", "Pig") where the string key is
            // plural ("Goats").
            std::string singular(select->_stringName._data);
            if (singular.size() > 1 && singular.back() == 's') {
                singular.pop_back();
                sprite = UI::Sprite(::Object::ExternalPtr<UI::SpriteSheet>(sheet),
                                    System::String(singular.c_str()));
            }
        }
        if (sprite.spriteIndex < 0) {   // no sprite of that name: the select sprite, as before
            if (g_toldNoSprite.insert(type).second) {   // once per type
                std::fprintf(stderr,
                             "[FarmingInfo] no sprite \"%s\" in the sheet (string \"%s\", "
                             "select sprite \"%s\"): the select sprite is used\n",
                             spriteName._data != nullptr ? spriteName._data : "",
                             select->_stringName._data != nullptr ? select->_stringName._data : "",
                             select->_spriteName._data != nullptr ? select->_spriteName._data : "");
            }
            sprite = UI::Sprite(::Object::ExternalPtr<UI::SpriteSheet>(select->_spriteSheet),
                                select->_spriteName);
        }
        label->SetSprite(&sprite);
        // Every icon the same size (the label draws its sprite into _iconWidth x _iconHeight): the sheets
        // hold 16 and 32 pixel sprites (the retail "Cows" is 16, the rest 32), so their own sizes would show
        // unevenly.
        label->_iconWidth = kIconSize;
        label->_iconHeight = kIconSize;
        label->SetNeedsSizeCalc();
        UI::String text(::Object::ExternalPtr<UI::StringTable>(select->_stringTable), select->_stringName);
        label->SetText(&text);
        // As retail: silver, and shown (retail's label is hidden until it has a farm type).
        label->SetColor(0xFFC0C0C0u);
        label->SetFlagsOnOff(0, UI::kElementFlagHidden);
        return;
    }
}

// The rows the entries make: per section a header, then its types (unless the section is folded, or the
// check box limits the list to the types the town has or uses). A section with no types has no header.
std::vector<Row> RowsFor(const std::vector<Entry>& entries) {
    std::vector<Row> rows;
    for (int c = 0; c < kCategoryCount; ++c) {
        int total = 0;
        int owned = 0;
        for (const Entry& e : entries) {
            if (e.category != c) continue;
            ++total;
            if (e.owned) ++owned;
        }
        if (total == 0) continue;
        Row header;
        header.category = c;
        header.ownedCount = owned;
        header.total = total;
        header.collapsed = g_collapsed[c];
        rows.push_back(header);
        if (g_collapsed[c]) continue;
        for (const Entry& e : entries) {
            if (e.category != c) continue;
            if (g_onlyOwned && !e.owned && e.tally.inUse == 0) continue;
            Row r;
            r.type = e.type;
            r.category = c;
            r.owned = e.owned;
            r.tally = e.tally;
            rows.push_back(r);
        }
    }
    return rows;
}

bool SameShape(const std::vector<Row>& a, const std::vector<Row>& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (a[i].type != b[i].type || a[i].category != b[i].category ||
            a[i].collapsed != b[i].collapsed) {
            return false;
        }
    }
    return true;
}

void ShowRow(Row& row, const Row& now, bool all) {
    if (now.type == nullptr) {   // a section header
        if (all) SetText(row.sectionName, OurText(kSectionKeys[now.category]));
        if (all) SetText(row.foldText, now.collapsed ? "+" : "-");
        if (all || row.ownedCount != now.ownedCount || row.total != now.total) {
            if (row.sectionOwned != nullptr) {   // "@0 / @1"
                row.sectionOwned->SetParameter(0, System::String(Grouped(now.ownedCount).c_str()));
                row.sectionOwned->SetParameter(1, System::String(Grouped(now.total).c_str()));
            }
        }
        row.ownedCount = now.ownedCount;
        row.total = now.total;
        return;
    }
    if (all) SetName(row.name, now.type);
    if (all || row.owned != now.owned) {
        SetText(row.ownedText, OurText(now.owned ? "FarmingYes" : "FarmingNo"));
    }
    if (all || row.tally.inUse != now.tally.inUse) SetText(row.inUse, Grouped(now.tally.inUse));
    if (all || row.tally.area != now.tally.area) SetText(row.tiles, Grouped(now.tally.area));
    if (all || row.tally.items != now.tally.items) SetText(row.items, Grouped(now.tally.items));
    row.owned = now.owned;
    row.tally = now.tally;
}

void BuildRows(Tab& tab, const std::vector<Row>& rows) {
    tab.rows.clear();
    const UI::Dialog* dialog = LoadDialog(kWindowRsc);
    UI::ElementDescription* sectionRow = LoadDescription(kSectionRsc);
    UI::ElementDescription* itemRow = LoadDescription(kItemRsc);
    if (dialog == nullptr || sectionRow == nullptr || itemRow == nullptr) {
        std::fprintf(stderr, "[FarmingInfo] the row templates did not load: empty tab\n");
        return;
    }
    tab.table->SetSize(static_cast<int32_t>(rows.size()), 1);   // clears the old rows
    for (size_t i = 0; i < rows.size(); ++i) {
        const bool header = rows[i].type == nullptr;
        Object::InternalPtr<UI::Element> cell;
        (header ? sectionRow : itemRow)->CreateInstance(&cell, dialog);
        if (cell.Get() == nullptr) {
            std::fprintf(stderr, "[FarmingInfo] row %d was not created\n", static_cast<int>(i));
            break;
        }
        Row row = rows[i];
        if (header) {
            row.sectionName = FindElement<UI::TextElement>(cell.Get(), "textFarmingSectionName");
            row.foldText = FindElement<UI::TextElement>(cell.Get(), "textFarmingFold");
            if (UI::Element* fold = cell.Get()->FindElement(System::String("buttonFarmingFold")).Get()) {
                fold->SetElementId(kFoldButtonBase + rows[i].category);
            }
            row.sectionOwned = FindElement<UI::TextElement>(cell.Get(), "textFarmingSectionOwned");
            // the fold button and the name make the name column's width (the count is under Owned)
            if (UI::Element* fold = cell.Get()->FindElement(System::String("buttonFarmingFold")).Get()) {
                int32_t w = 0;
                int32_t h = 0;
                fold->GetPaddedSize(w, h);
                if (row.sectionName != nullptr && w < kNameColumn) {
                    row.sectionName->_minWidth = kNameColumn - w - kCellPad;
                    row.sectionName->SetNeedsSizeCalc();
                }
            }
        } else {
            row.name = FindElement<UI::LabelElement>(cell.Get(), "labelFarmingName");
            row.ownedText = FindElement<UI::TextElement>(cell.Get(), "textFarmingOwned");
            row.inUse = FindElement<UI::TextElement>(cell.Get(), "textFarmingInUse");
            row.tiles = FindElement<UI::TextElement>(cell.Get(), "textFarmingTiles");
            row.items = FindElement<UI::TextElement>(cell.Get(), "textFarmingItems");
            row.go = cell.Get()->FindElement(System::String("buttonFarmingGo")).Get();
            if (row.go != nullptr) row.go->SetElementId(kGoButtonBase + static_cast<int32_t>(i));
        }
        Row blank;   // nothing shown yet: every figure is set below
        blank.type = rows[i].type;
        blank.category = rows[i].category;
        blank.name = row.name;
        blank.sectionName = row.sectionName;
        blank.sectionOwned = row.sectionOwned;
        blank.foldText = row.foldText;
        blank.collapsed = rows[i].collapsed;
        blank.ownedText = row.ownedText;
        blank.inUse = row.inUse;
        blank.tiles = row.tiles;
        blank.items = row.items;
        blank.go = row.go;
        ShowRow(blank, rows[i], true);
        tab.table->SetChild(&cell, static_cast<int32_t>(i));
        tab.rows.push_back(blank);
    }
}

void Refresh(Tab& tab) {
    std::vector<Entry> entries = tab.types;
    Count(entries);
    const std::vector<Row> now = RowsFor(entries);
    if (!tab.shown || !SameShape(now, tab.rows)) {
        BuildRows(tab, now);
        tab.shown = true;
        return;
    }
    for (size_t i = 0; i < now.size(); ++i) ShowRow(tab.rows[i], now[i], false);
}

// The window's page frame is as wide as its widest page and the tab strip is left out of it
// (storage_metrics/townhall_tab.cpp FitTabStrip has the working): the page gets a floor that brings the frame
// out to the last button.
// The game's own Trade Items tab (TownHall.rsc: buttonAgri / agriTab, "Acquired Seeds and Livestock")
// lists the seeds and animals the town has: a part of what this tab shows. This tab takes its place: the
// button is hidden, which the tab bar leaves out of its layout (TabElement::ComputeSize skips a hidden
// button), so the window is one tab shorter. Found by the page holding the agriTable. Returns its tab
// index, -1 when there is no such tab.
int32_t HideTradeItemsTab(UI::TabElement* tabs) {
    for (int32_t i = 0; i < tabs->_tabCount; ++i) {
        UI::Element* button = tabs->GetTabButton(i);
        UI::Element* page = tabs->GetTabPage(i);
        if (page == nullptr || button == nullptr) continue;
        if (page->FindElement(System::String("agriTable")).Get() == nullptr) continue;
        button->SetFlagsOnOff(UI::kElementFlagHidden, 0);
        tabs->SetNeedsSizeCalc();
        return i;
    }
    return -1;
}

void FitTabStrip(UI::TabElement* tabs, UI::Element* page) {
    tabs->ComputeSize();
    const int32_t strip = tabs->_tabBarWidth - 2 * tabs->_gap;
    if (page->_minWidth < strip) {
        page->_minWidth = strip;
        page->SetNeedsSizeCalc();
    }
}

}  // namespace

void TownHallCreated(const TownHallUI* hall, UI::TabElement* tabs) {
    if (!Ext().farming_info || tabs == nullptr || g_tabs.count(hall) != 0) return;
    UI::ElementDescription* button = LoadDescription(kButtonRsc);
    UI::ElementDescription* page = LoadDescription(kPageRsc);
    if (button == nullptr || page == nullptr) return;
    Object::InternalPtr<UI::Element> root = tabs->AddTab(Object::ExternalPtr<UI::ElementDescription>(button),
                                                         Object::ExternalPtr<UI::ElementDescription>(page));
    if (root.Get() == nullptr) {
        std::fprintf(stderr, "[FarmingInfo] AddTab failed: no Farming tab\n");
        return;
    }
    // This tab replaces it; hidden before the strip is measured.
    const int32_t retailAgri = HideTradeItemsTab(tabs);
    FitTabStrip(tabs, root.Get());
    if (g_tabs.empty()) g_toldNoSprite.clear();
    Tab tab;
    tab.tabs = tabs;
    tab.retailAgri = retailAgri;
    tab.types = ListTypes();   // once per window: a refresh only counts
    tab.index = tabs->_tabCount - 1;
    tab.table = FindElement<UI::TableElement>(root.Get(), "tableFarmingInfo");
    if (tab.table == nullptr) {
        std::fprintf(stderr, "[FarmingInfo] no tableFarmingInfo in the page: empty tab\n");
    }
    tab.check = root.Get()->FindElement(System::String("checkFarmingOnlyOwned")).Get();
    if (tab.check != nullptr) {
        tab.check->SetElementId(kOnlyOwnedId);
        if (::Object::IsDerivedFromNullSafe(tab.check, UI::CheckElement::TypeId())) {
            static_cast<UI::CheckElement*>(tab.check)->_checked = g_onlyOwned ? 1 : 0;
        }
    }
    g_tabs[hall] = tab;
    std::fprintf(stderr,
                 "[FarmingInfo] the Farming tab is tab %d of the Town Hall window "
                 "(the Trade Items tab is %d)\n",
                 static_cast<int>(tab.index), static_cast<int>(retailAgri));
}

void TownHallUpdate(const TownHallUI* hall) {
    if (g_tabs.empty()) return;
    const auto found = g_tabs.find(hall);
    if (found == g_tabs.end()) return;
    Tab& tab = found->second;
    if (tab.retailAgri >= 0 && tab.tabs->GetActiveTab() == tab.retailAgri) {
        // A record of the window on the game's Trade Items tab (hidden now): this tab.
        tab.tabs->SetActiveTab(tab.index);
    }
    if (tab.table == nullptr || tab.tabs->GetActiveTab() != tab.index) {
        tab.frames = 0;   // the next time it shows, it refreshes at once
        return;
    }
    if (tab.frames++ % kRefreshFrames != 0) return;
    Refresh(tab);
}

void TownHallClosed(const TownHallUI* hall) {
    if (!g_tabs.empty()) g_tabs.erase(hall);
}

bool Button(TownHallUI* hall, int32_t id) {
    if (g_tabs.empty() || id < kGoButtonBase) return false;
    const auto found = g_tabs.find(hall);
    if (found == g_tabs.end()) return false;
    Tab& tab = found->second;
    if (id == kOnlyOwnedId) {   // the check box: every type <-> the types the town has
        UI::Element* check = tab.check;
        if (::Object::IsDerivedFromNullSafe(check, UI::CheckElement::TypeId())) {
            g_onlyOwned = static_cast<UI::CheckElement*>(check)->_checked != 0;
        } else {
            g_onlyOwned = !g_onlyOwned;
        }
        if (tab.table != nullptr) Refresh(tab);
        return true;
    }
    if (id >= kFoldButtonBase && id < kFoldButtonBase + kCategoryCount) {   // a section's fold button
        bool& folded = g_collapsed[id - kFoldButtonBase];
        folded = !folded;
        if (tab.table != nullptr) Refresh(tab);
        return true;
    }
    const int row = static_cast<int>(id - kGoButtonBase);
    if (row < 0 || row >= static_cast<int>(tab.rows.size()) ||
        tab.rows[static_cast<size_t>(row)].type == nullptr) {
        return false;
    }
    const Row& r = tab.rows[static_cast<size_t>(row)];
    const std::vector<ComponentEntity*> fields = FieldsOf(r.type, r.category);
    int& last = tab.lastVisited[r.type];
    const int next = NextField(last, static_cast<int>(fields.size()));
    if (next < 0) return true;   // none of that kind: nothing to go to
    last = next;
    GameUpdateLoop* loop = GameUpdateLoop::_singleton;
    if (loop == nullptr || loop->m_toolManager == nullptr || hall->_dialog == nullptr) return true;
    UI::DialogInstance* dialogInst = hall->_dialog;
    ComponentEntity* entity = fields[static_cast<size_t>(next)];
    loop->m_toolManager->CenterOnEntity(&dialogInst, &entity);
    return true;
}

int32_t SavedTab(const TownHallUI* hall, int32_t tab) {
    if (g_tabs.empty()) return tab;
    const auto found = g_tabs.find(hall);
    if (found == g_tabs.end() || tab < found->second.index) return tab;
    return 0;
}

}  // namespace FarmingInfo
}  // namespace Ext
