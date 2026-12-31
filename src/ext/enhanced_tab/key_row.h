// src/ext/enhanced_tab/key_row.h -- a row of the Enhanced tab for an extension's own key (ui/own_key.h)
//
// NOT RETAIL. A button with the key's name; a click opens the game's own "press a key" window (the Input tab's,
// OptionInputBindDialog) and the key pressed there is the extension's at once. A key the game uses for something else
// is refused, but for the saved camera views', and so is a key of another row like this, or one that the Find
// Buildings page or the Music page has while its extension is on. None (0) comes only from settings.cfg: the
// window takes a click on its Unbind for the key "Mouse 1", on the Input tab too, and that is no key here.
// The row shows while its extension is on.
#pragma once

#include <cstdint>

namespace UI {
class ButtonElement;
class Element;
class TextElement;
}

namespace Ext {
namespace EnhancedTab {

class KeyRow {
public:
    // `valueKey`: the settings key without "ext."; the three elements are EnhancedOptions.rsc's; `title` is the
    // text of ExtensionsStringTable.rsc that the window that waits for a key shows for it.
    KeyRow(const char* valueKey, const char* label, const char* button, const char* name, const char* title,
           int32_t buttonId)
        : valueKey_(valueKey), label_(label), button_(button), name_(name), title_(title), buttonId_(buttonId) {}

    void Open(UI::Element* page, bool on);
    void Close();
    bool Button(int32_t elementId);   // Contribution::button

private:
    int Key() const;
    void Show(const char* text, int refused = 0) const;

    const char* valueKey_;
    const char* label_;
    const char* button_;
    const char* name_;
    const char* title_;
    int32_t buttonId_;
    UI::ButtonElement* shown_ = nullptr;
    UI::TextElement* text_ = nullptr;
};

}  // namespace EnhancedTab
}  // namespace Ext
