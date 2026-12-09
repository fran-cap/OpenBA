// ============================================================================
// src/ext/load_towns/load_towns_dialog.cpp -- ext.load_towns: the Load screen's town list
// ============================================================================
// See load_towns_dialog.h. The elements are Dialog/LoadTowns.rsc (pageSelectTowns, buttonLoadTown
// and what they hold). Standalone code, not a retail body: each failed step is logged as
// [LoadTowns] and leaves the game's own page in use.
// ============================================================================
#include "ui/TextElement.h"
#include "ui/ButtonElement.h"
#include "ui/PageElement.h"
#include "ui/TableElement.h"
#include "ui/ElementDescription.h"
#include "ui/Element.h"
#include "ui/DialogInstance.h"
#include "save/SaveLoad.h"
#include "object/External.h"
#include "object/Internal.h"
#include "object/TypeInfo.h"
#include "system/Filename.h"
#include "system/String.h"
#include "Dialog/SaveLoadDialog.h"

#include "ext/load_towns/load_towns_dialog.h"

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "ext/load_towns/load_towns.h"
#include "ext/registry.h"
#include "ext/resources/text_provider.h"
#include "ext/toolbar/toolbar.h"
#include "ext/ui/list_width.h"

namespace Ext {
namespace LoadTowns {

namespace {

constexpr const char* kResource = "Dialog/LoadTowns.rsc";
constexpr const char* kPageObject = "Dialog/LoadTowns.rsc:pageSelectTowns";
constexpr const char* kButtonObject = "Dialog/LoadTowns.rsc:buttonLoadTown";
constexpr int kUnset = -2;   // "the newest town" until the player picks

int g_resourceState = -1;   // -1 not checked, 0 unusable, 1 every object loads

bool ResourceUsable() {
    int& state = g_resourceState;
    if (state >= 0) return state == 1;
    state = 0;
    ::Object::ExternalFactory* const factory = ::Object::ExternalFactory::_singleton;
    if (factory == nullptr) return false;
    const std::string prefix = std::string(kResource) + ":";
    int checked = 0;
    int missing = 0;
    bool sawRoot = false;
    for (int i = 0, n = ::Ext::Resources::TextObjectCount(); i < n; ++i) {
        std::string path;
        if (!::Ext::Resources::TextObjectAt(i, path) || path.compare(0, prefix.size(), prefix) != 0) continue;
        ++checked;
        if (path == prefix + "pageSelectTowns") sawRoot = true;
        if (factory->FindOrLoad(System::Filename(path.c_str())) == nullptr) {
            std::fprintf(stderr, "[LoadTowns] %s did not load\n", path.c_str());
            ++missing;
        }
    }
    state = (sawRoot && checked > 0 && missing == 0) ? 1 : 0;
    std::fprintf(stderr, "[LoadTowns] %d object(s) of %s checked, %d missing: %s\n", checked,
                 kResource, missing,
                 state == 1 ? "the town list is added" : "the Load screen is left as it is");
    return state == 1;
}

// What is known of the dialog being served (one Load screen is open at a time).
struct State {
    SaveLoadDialog* dialog = nullptr;   // null: no dialog is served
    UI::TableElement* townTable = nullptr;
    int want = kUnset;                  // the group chosen (kAllTowns for All saves)
    int filter = kAllTowns;             // the group shown now
    std::vector<System::String> names;  // names[group]: that town's description
    std::vector<int> groupOf;           // per save: its group, or -1
    std::vector<Town> towns;
    std::vector<int> visible;           // save indexes shown, in table order
    std::vector<UI::Element*> buttons;  // row 0 = All saves, then one per town
    int total = 0;                      // every save, for the All saves button
};
// Never destroyed: `names` holds System::String, which frees through the game's allocator, and that
// is already gone when static destructors run at exit (the access violation on quit).
State& g = *new State;

bool Serves(SaveLoadDialog* dialog) { return dialog != nullptr && g.dialog == dialog; }

System::String Number(int n) { return System::String(std::to_string(n).c_str()); }

void SetText(UI::Element* button, const char* name, const System::String& text) {
    if (button == nullptr) return;
    UI::Element* e = button->FindElement(System::String(name)).Get();
    if (e != nullptr && ::Object::IsDerivedFromNullSafe(e, UI::TextElement::TypeId())) {
        static_cast<UI::TextElement*>(e)->SetParameter(0, text);
    }
}

// A town button built from its description; null when it does not build.
Object::InternalPtr<UI::Element> BuildButton(SaveLoadDialog* dialog) {
    Object::InternalPtr<UI::Element> made;
    ::Object::ExternalFactory* factory = ::Object::ExternalFactory::_singleton;
    const ::Object::External* res =
        factory != nullptr ? factory->FindOrLoad(System::Filename(kButtonObject)) : nullptr;
    if (::Object::IsDerivedFromNullSafe(res, UI::ElementDescription::TypeId())) {
        static_cast<const UI::ElementDescription*>(res)->CreateInstance(&made, dialog->_dialog);
    }
    return made;
}

// Each button's texts (the town's name, or "All saves" / "(no name)" from the string table, and its number of
// saves) and colors. The chosen town's button has its text drawn at full strength, the others dimmed, and the
// marker (">") before its name shown (a button's own color is reset by its state, so the marker is what shows
// for certain); on the others the marker is there but transparent, so the names stay in line.
void ColorButtons() {
    for (size_t i = 0; i < g.buttons.size(); ++i) {
        UI::Element* const button = g.buttons[i];
        if (button == nullptr) continue;
        const bool all = (i == 0);
        const bool selected = all ? (g.filter == kAllTowns) : (g.towns[i - 1].group == g.filter);
        int count = g.total;
        UI::Element* const nameText = button->FindElement(System::String("textTownName")).Get();
        if (all) {
            Toolbar::SetTableText(nameText, "LoadTownsAll");
        } else {
            const Town& t = g.towns[i - 1];
            const System::String& name = g.names[static_cast<size_t>(t.group)];
            if (name.GetLength() == 0) {
                Toolbar::SetTableText(nameText, "LoadTownsNoName");
            } else {
                SetText(button, "textTownName", name);
            }
            count = t.count;
        }
        SetText(button, "textTownCount", Number(count));
        const uint32_t color = selected ? 0xffffffffu : 0xffa0a0a0u;
        for (const char* child : {"textTownName", "textTownCount"}) {
            UI::Element* const e = button->FindElement(System::String(child)).Get();
            if (e != nullptr) e->SetColor(color);
        }
        UI::Element* const marker = button->FindElement(System::String("textTownMarker")).Get();
        if (marker != nullptr) marker->SetColor(selected ? 0xffffffffu : 0x00ffffffu);
    }
}

void RebuildTownButtons(SaveLoadDialog* dialog, int totalSaves) {
    g.buttons.clear();
    g.total = totalSaves;
    if (g.townTable == nullptr) return;
    const int rows = static_cast<int>(g.towns.size()) + 1;
    // the buttons fill the list's viewport (the game's scroll bar, or a mod's, is left out)
    const int32_t width = Ext::ListWidth(g.townTable);
    g.townTable->SetSize(rows, 1);
    for (int r = 0; r < rows; ++r) {
        Object::InternalPtr<UI::Element> button = BuildButton(dialog);
        if (button.Get() == nullptr) {
            g.buttons.push_back(nullptr);
            continue;
        }
        UI::Element* raw = button.Get();
        // The width goes on the button's content row, not on the button: a button is as wide as its
        // content, and ext.phone_menu leaves alone a button whose own minimum is not its description's
        // (touch_size.cpp FitButton), so these would stay too small for a finger.
        UI::Element* const row = raw->FindElement(System::String("rowLoadTown")).Get();
        if (width > 0 && row != nullptr) {
            row->_minWidth = width;
        }
        const int group = r == 0 ? -1 : g.towns[static_cast<size_t>(r - 1)].group;
        raw->SetElementId(kTownButtonBase + 1 + group);
        g.townTable->SetChild(&button, r);
        g.buttons.push_back(raw);
    }
    ColorButtons();
}

}  // namespace

void Opened(SaveLoadDialog* dialog) {
    g = State();
    if (dialog == nullptr || dialog->mode == 0 || !::Ext::Ext().load_towns || !ResourceUsable()) return;
    if (dialog->mainPage == nullptr) return;
    ::Object::ExternalFactory* factory = ::Object::ExternalFactory::_singleton;
    const ::Object::External* pageRes =
        factory != nullptr ? factory->FindOrLoad(System::Filename(kPageObject)) : nullptr;
    if (!::Object::IsDerivedFromNullSafe(pageRes, UI::ElementDescription::TypeId())) return;
    Object::InternalPtr<UI::Element> page;
    static_cast<const UI::ElementDescription*>(pageRes)->CreateInstance(&page, dialog->_dialog);
    if (page.Get() == nullptr) {
        std::fprintf(stderr, "[LoadTowns] the page did not build\n");
        return;
    }
    dialog->mainPage->AddChild(&page);
    UI::Element* towns = dialog->FindElement(System::String("tableLoadTowns")).Get();
    UI::Element* saves = dialog->FindElement(System::String("tableLoadSaves")).Get();
    if (towns == nullptr || saves == nullptr ||
        !::Object::IsDerivedFromNullSafe(towns, UI::TableElement::TypeId()) ||
        !::Object::IsDerivedFromNullSafe(saves, UI::TableElement::TypeId())) {
        std::fprintf(stderr, "[LoadTowns] the page has no tables (towns %p, saves %p)\n",
                     static_cast<void*>(towns), static_cast<void*>(saves));
        return;
    }
    g.townTable = static_cast<UI::TableElement*>(towns);
    // The dialog fills the saves table of the new page.
    dialog->tableSaveList = static_cast<UI::TableElement*>(saves);
    g.dialog = dialog;
}

int SelectPage(SaveLoadDialog* dialog) { return Serves(dialog) ? 2 : 1; }

void Refresh(SaveLoadDialog* dialog) {
    if (!Serves(dialog)) return;
    ::Save::SaveLoad* saveLoad = ::Save::SaveLoad::_singleton;
    if (saveLoad == nullptr) return;
    const int count = dialog->saveCount;
    g.names.clear();
    g.groupOf.assign(static_cast<size_t>(count > 0 ? count : 0), -1);
    int total = 0;
    for (int i = 0; i < count; ++i) {
        const ::Save::SaveLoad::SaveInfo& info = saveLoad->GetSaveInfo(i);
        if (info.saveIndex < 0) continue;
        ++total;
        int group = -1;
        for (size_t k = 0; k < g.names.size(); ++k) {
            if (g.names[k] == info.description) {
                group = static_cast<int>(k);
                break;
            }
        }
        if (group < 0) {
            g.names.push_back(info.description);
            group = static_cast<int>(g.names.size()) - 1;
        }
        g.groupOf[static_cast<size_t>(i)] = group;
    }
    g.towns = BuildTowns(g.groupOf);
    g.filter = ResolveFilter(g.groupOf, g.want);
    g.visible = VisibleSaves(g.groupOf, g.filter);
    dialog->selectedIndex = KeepSelection(g.visible, dialog->selectedIndex);
    RebuildTownButtons(dialog, total);
}

int ShownCount(SaveLoadDialog* dialog) {
    return Serves(dialog) ? static_cast<int>(g.visible.size()) : dialog->saveCount;
}

int SaveAt(SaveLoadDialog* dialog, int slot) {
    if (!Serves(dialog)) return slot;
    return (slot >= 0 && slot < static_cast<int>(g.visible.size()))
               ? g.visible[static_cast<size_t>(slot)]
               : slot;
}

bool Button(SaveLoadDialog* dialog, int32_t id) {
    if (!Serves(dialog) || id < kTownButtonBase) return false;
    const int group = static_cast<int>(id - kTownButtonBase) - 1;   // -1: All saves
    g.want = group < 0 ? kAllTowns : group;
    g.filter = ResolveFilter(g.groupOf, g.want);
    g.visible = VisibleSaves(g.groupOf, g.filter);
    dialog->selectedIndex = KeepSelection(g.visible, -1);   // the newest save of the town
    ColorButtons();
    return true;
}

}  // namespace LoadTowns
}  // namespace Ext
