// src/ext/enhanced_tab/key_row.cpp -- key_row.h
#include "ext/enhanced_tab/key_row.h"

#include "ext/registry.h"
#include "ext/toolbar/toolbar.h"
#include "ext/ui/find_element.h"
#include "ext/ui/own_key.h"

#include "Dialog/OptionInputBindDialog.h"
#include "input/Device.h"
#include "input/input_key_tables.h"
#include "io/Persistence.h"
#include "object/External.h"
#include "object/TypeInfo.h"
#include "system/Filename.h"
#include "system/MemoryAllocator.h"
#include "system/String.h"
#include "ui/ButtonElement.h"
#include "ui/Dialog.h"
#include "ui/DialogInstance.h"
#include "ui/Element.h"
#include "ui/String.h"
#include "ui/TextElement.h"
#include "ui/UserInterface.h"

#include <cstring>
#include <new>

namespace Ext {
namespace EnhancedTab {

namespace {

constexpr int32_t kBound = 1;     // MessageDialog's results, as OptionsDialog::OnInputBindClick reads them
constexpr int32_t kCleared = 2;
constexpr int32_t kKeyboard = 1;

// The keys the rows are for: two of them never share one, also while an extension is off.
constexpr const char* kOwnKeys[] = { "remove_tool_key" };

// The keys other extensions keep on their own pages, and what they are until the player changes them.
struct PageKey {
    const char* setting;
    const char* row;
    int first;
};
constexpr PageKey kPageKeys[] = { { "building_finder_hotkey", "building_finder", 'H' },
                                  { "music_controls_hotkey", "music_controls", 'M' } };

int ValueOf(const char* valueKey) {
    const ValueKey* key = FindValueKey(valueKey);
    return key != nullptr ? Value(*key) : 0;
}

bool TakenByAnother(const char* valueKey, int vk) {
    if (vk == 0) return false;
    for (const char* other : kOwnKeys) {
        if (std::strcmp(other, valueKey) != 0 && ValueOf(other) == vk) return true;
    }
    const ::IO::Persistence* settings = ::IO::Persistence::_singleton;
    for (const PageKey& other : kPageKeys) {
        const Entry* row = FindEntry(other.row);
        int key = other.first;
        if (settings != nullptr) settings->Get("ext", other.setting, key);
        if (row != nullptr && Active(*row) && key == vk) return true;
    }
    return false;
}

// The game's window that waits for a key; false when the player closed it without one. `vk`: 0 for Clear.
bool AskForKey(UI::UserInterface& ui, const System::String& title, int& vk) {
    ::Object::ExternalFactory* factory = ::Object::ExternalFactory::_singleton;
    const ::Object::External* ext =
        factory != nullptr ? factory->FindOrLoad(System::Filename("Dialog/Options.rsc:inputBind")) : nullptr;
    if (!::Object::IsDerivedFromNullSafe(ext, UI::Dialog::TypeId())) return false;
    void* mem = System::MemoryAllocator::MemAlloc(sizeof(OptionInputBindDialog), 8);
    if (mem == nullptr) return false;
    OptionInputBindDialog* window = ::new (mem) OptionInputBindDialog(&ui, static_cast<const UI::Dialog*>(ext),
                                                                      Object::InternalPtr<UI::DialogInstance>());
    Object::InternalPtr<UI::DialogInstance> ref(window);
    if (UI::Element* text = window->FindElementType(UI::TextElement::TypeId()).Get()) {
        static_cast<UI::TextElement*>(text)->SetParameter(0, title);
    }
    const int result = ui.ShowDialog(&ref);
    const int device = window->inputType;
    const int index = window->keyIndex;
    ref.DeletePtr();
    if (result == kCleared) {
        vk = 0;
        return true;
    }
    if (result != kBound || device != kKeyboard || index < 0 || index >= Input::Device::kKeyboardInputCount) {
        return false;
    }
    vk = Input::KeyTables::kIndexToVirtualKey[index];
    return true;
}

System::String Text(const char* key) {
    const UI::String text = Toolbar::OurString(key);
    return text.IsValid() ? text.operator System::String() : System::String();
}

System::String NameOf(int vk) { return vk != 0 ? System::String(OwnKey::Name(vk).c_str()) : Text("OwnKeyNone"); }

// The interface the page is in: only the root of a dialog knows its dialog.
UI::UserInterface* InterfaceOf(const UI::Element* e) {
    for (; e != nullptr; e = e->_parent) {
        if (e->_dialogParent != nullptr) return e->_dialogParent->_ui;
    }
    return nullptr;
}

}  // namespace

int KeyRow::Key() const { return ValueOf(valueKey_); }

// The key's name, or a text about the key `refused` with that name in it.
void KeyRow::Show(const char* text, int refused) const {
    if (text_ == nullptr) return;
    Toolbar::SetTableText(text_, text);
    text_->SetParameter(0, NameOf(Key()));
    text_->SetParameter(1, NameOf(refused));
}

void KeyRow::Open(UI::Element* page, bool on) {
    shown_ = FindElement<UI::ButtonElement>(page, button_);
    text_ = FindElement<UI::TextElement>(page, name_);
    if (shown_ != nullptr) {
        shown_->SetElementId(buttonId_);
        shown_->Hide(!on);
    }
    if (UI::Element* label = FindElement<UI::TextElement>(page, label_)) label->Hide(!on);
    Show("OwnKey");
}

void KeyRow::Close() {
    shown_ = nullptr;
    text_ = nullptr;
}

bool KeyRow::Button(int32_t elementId) {
    if (elementId != buttonId_ || shown_ == nullptr) return false;
    UI::UserInterface* ui = InterfaceOf(shown_);
    int vk = 0;
    if (ui == nullptr || !AskForKey(*ui, Text(title_), vk)) return true;
    if (!OwnKey::Allowed(vk)) {
        Show("OwnKeyAllowed");
    } else if (OwnKey::TakenByGame(vk) || TakenByAnother(valueKey_, vk)) {
        Show("OwnKeyTaken", vk);
    } else if (const ValueKey* key = FindValueKey(valueKey_)) {
        SetValueAndRecord(*key, vk);
        PersistSettings();
        Show("OwnKey");
    }
    return true;
}

}  // namespace EnhancedTab
}  // namespace Ext
