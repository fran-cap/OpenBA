// ============================================================================
// src/ext/music_controls/toolbar_page.cpp -- ext.music_controls' page in the extension window (NOT RETAIL)
// ============================================================================
// docs/extensions/handins/MUSICCONTROLS.md, src/ext/ui/Dialog/MusicControlsPage.rsc. The controls
// themselves are the View's (music_view.h), the same as the player window's. The page adds the two buttons
// of the window: "Open Player Window", and the hotkey button (the key that opens or closes the window on the
// map, changed the way the Find Buildings page changes its own: press the button, then the key).
// ============================================================================

// The runtime type headers first (moddialog.cpp's note: Volume.h's Rectangle).
#include "ui/TextElement.h"
#include "ui/ButtonElement.h"
#include "ui/ElementDescription.h"
#include "ui/Element.h"
#include "ui/UserInterface.h"
#include "object/External.h"
#include "object/Internal.h"
#include "object/TypeInfo.h"
#include "system/String.h"
#include "Game/GameUpdateLoop.h"

#include "ext/music_controls/music_controls.h"
#include "ext/music_controls/music_view.h"
#include "ext/toolbar/toolbar.h"
#include "ext/ui/find_element.h"

#include <cstdint>
#include <string>

namespace Ext {
namespace MusicControls {

namespace {

// Local element ids (the host adds the page's idBase); 10-13 are the View's buttons.
constexpr int32_t kWindowId = 14;     // "Open Player Window"
constexpr int32_t kKeyId = 15;        // the hotkey button

View g_view;
UI::TextElement* g_keyText = nullptr;       // the hotkey button's label
UI::TextElement* g_message = nullptr;       // what the last hotkey press came to
std::string g_keyShown;                     // the hotkey button's label as last drawn
bool g_pendingWindow = false;               // a button was pressed: acted on in the next tick
bool g_pendingKey = false;

void SetText(UI::TextElement* text, const std::string& value) {
    if (text != nullptr) text->SetParameter(0, System::String(value.c_str()));
}

// The hotkey button reads "Player Window Hotkey: M"; "Press a key..." while it waits for the key. Written
// only when it changed.
void ShowKeyLabel() {
    const std::string label = HotkeyLabel();
    if (label == g_keyShown) return;
    g_keyShown = label;
    SetText(g_keyText, label);
}

void PageOpen(UI::Element* page, int32_t idBase) {
    g_view.Bind(page, idBase);
    g_keyText = FindElement<UI::TextElement>(page, "textMusicKey");
    g_message = FindElement<UI::TextElement>(page, "textMusicMessage");
    UI::ButtonElement* window = FindElement<UI::ButtonElement>(page, "buttonMusicWindow");
    if (window != nullptr) window->SetElementId(idBase + kWindowId);
    UI::ButtonElement* key = FindElement<UI::ButtonElement>(page, "buttonMusicKey");
    if (key != nullptr) key->SetElementId(idBase + kKeyId);
    g_pendingWindow = false;
    g_pendingKey = false;
    g_keyShown.clear();
    TakeHotkeyMessage();   // one from an earlier visit is stale
    ShowKeyLabel();
    SetText(g_message, "");
}

bool PageChanged(UI::Element* /*page*/, int32_t id) {
    if (g_view.Press(id)) return true;
    if (id == kWindowId) {
        g_pendingWindow = true;
        return true;
    }
    if (id == kKeyId) {
        g_pendingKey = true;
        return true;
    }
    return false;
}

// Every frame the page shows: a track ends, or the game pauses the music itself, while the page is open.
void PageTick() {
    g_view.Show();
    ShowKeyLabel();
    const std::string message = TakeHotkeyMessage();
    if (!message.empty()) SetText(g_message, message);
    if (g_pendingKey) {
        g_pendingKey = false;
        BeginHotkeyCapture();
        SetText(g_message, "Press a letter, digit or F-key. Esc cancels.");
    }
    if (g_pendingWindow) {
        g_pendingWindow = false;
        const GameUpdateLoop* loop = GameUpdateLoop::_singleton;
        if (loop != nullptr) OpenPlayerWindow(loop->m_userInterface);
    }
}

void PageClose() {
    g_view.Unbind();
    g_keyText = nullptr;
    g_message = nullptr;
}

}  // namespace

}  // namespace MusicControls

namespace Toolbar {

const Contribution& MusicControlsPage() {
    static const Contribution c = { "music_controls", "MusicTab",
                                    "Dialog/MusicControlsPage.rsc:pageMusicControls", MusicControls::PageOpen,
                                    MusicControls::PageChanged, MusicControls::PageClose,
                                    MusicControls::PageTick };
    return c;
}

}  // namespace Toolbar
}  // namespace Ext
