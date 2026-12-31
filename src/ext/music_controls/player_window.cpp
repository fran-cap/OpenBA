// ============================================================================
// src/ext/music_controls/player_window.cpp -- ext.music_controls' player window and its hotkey (NOT RETAIL)
// ============================================================================
// docs/extensions/handins/MUSICCONTROLS.md. A utility-style window (Dialog/MusicWindow.rsc: the game's own
// title bar, not modal, no pause) with the same controls as the Music page, so the music can be steered
// while the extension window is closed. It is the favorites window's way
// (building_finder/favorites_window.cpp): the page's "Open Player Window" button opens it, a hotkey opens or
// closes it on the map, its title bar drags it and it sits where the player last left it during the session.
// The controls are the page's: one View (music_view.h) is bound to the window's elements and shown every
// frame the window is up.
//
// The hotkey (M until changed) is read once per frame, from GameUpdateLoop::Update, beside the Find Buildings
// hotkey: BeginFrame. It does nothing while a text box has the focus, nor while a dialog that pauses the game
// is open. A key the game binds is refused when the player picks another (the controls menu's own check), and
// so is the Find Buildings window's key.
// ============================================================================

// The runtime type headers first (moddialog.cpp's note: Volume.h's Rectangle).
#include "ui/TextElement.h"
#include "ui/ButtonElement.h"
#include "ui/ElementDescription.h"
#include "ui/Element.h"
#include "ui/DialogInstance.h"
#include "ui/UserInterface.h"
#include "input/Input.h"
#include "input/Device.h"
#include "input/input_key_tables.h"
#include "ui/String.h"
#include "ui/Dialog.h"
#include "object/External.h"
#include "object/Internal.h"
#include "object/TypeInfo.h"
#include "system/String.h"
#include "system/Filename.h"
#include "system/MemoryAllocator.h"
#include "io/Persistence.h"

#include "Game/game.h"
#include "Game/inputbindings.h"   // GameKey (the KeyMap ids)
#include "platform_input.h"        // Platform::Input::kVkEscape

#include "ext/building_finder/finder_core.h"   // Hotkey(): the favorites window's key
#include "ext/music_controls/music_controls.h"
#include "ext/music_controls/music_view.h"
#include "ext/registry.h"
#include "ext/toolbar/toolbar.h"
#include "ext/ui/own_key.h"

#include <cstdint>
#include <cstdio>
#include <new>
#include <string>

namespace Ext {
namespace MusicControls {

namespace {

constexpr const char* kWindowRsc = "Dialog/MusicWindow.rsc";
constexpr int32_t kCloseId = 1;
constexpr const char* kHotkeySetting = "music_controls_hotkey";
constexpr int kDefaultHotkey = 'M';

class PlayerWindow;
PlayerWindow* g_open = nullptr;   // the one open window (null when closed)
int g_x = 80;                     // where it was left (this session)
int g_y = 60;

const UI::Dialog* LoadDialog() {
    if (!::Object::ExternalFactory::_singleton) return nullptr;
    const ::Object::External* ext =
        ::Object::ExternalFactory::_singleton->FindOrLoad(System::Filename(kWindowRsc));
    if (!::Object::IsDerivedFromNullSafe(ext, UI::Dialog::TypeId())) {
        std::fprintf(stderr, "[MusicControls] %s did not load as a UI::Dialog (%p)\n", kWindowRsc,
                     static_cast<const void*>(ext));
        return nullptr;
    }
    return static_cast<const UI::Dialog*>(ext);
}

class PlayerWindow final : public UI::DialogInstance {
public:
    PlayerWindow(UI::UserInterface* ui, const UI::Dialog* dialog)
        : UI::DialogInstance(ui, dialog, Object::InternalPtr<UI::DialogInstance>(), nullptr, nullptr, 0) {}

    ~PlayerWindow() override {
        view_.Unbind();
        if (g_open == this) g_open = nullptr;
    }

    void OnOpened() override {
        g_open = this;
        Toolbar::SetTableText(FindElement(System::String("labelTitle")).Get(), "MusicWindowTitle");
        if (UI::Element* close = FindElement(System::String("buttonClose")).Get()) {
            close->SetElementId(kCloseId);
        }
        if (UI::Element* handle = FindElement(System::String("borderTitle")).Get()) {
            handle->SetElementId(0);
            handle->SetFlagsOnOff(UI::kElementFlagRaisesEvents, 0);
        }
        view_.Bind(GetRoot().Get(), 0);
    }

    void OnClosed() override {
        view_.Unbind();
        _dragging = false;
        if (g_open == this) g_open = nullptr;
        UI::DialogInstance::OnClosed();
    }

    void OnElementEvent(Object::InternalPtr<UI::Element>* element, UI::EventId msg, int32_t id, int32_t c,
                        int32_t d, int32_t e, void* userData) override {
        // The utility window's behavior, as the favorites window and the tree window: a press on the title
        // bar starts a drag, a release ends it, focus events bring the window to the front, the close
        // button closes it.
        if (msg == UI::EventId::LeftPress && id == 0) {
            _dragging = true;
            _dragOffsetX = c - _upperLeftX;
            _dragOffsetY = d - _upperLeftY;
        } else if (msg == UI::EventId::LeftRelease) {
            _dragging = false;
        } else if (msg >= UI::EventId::DialogLeftPress && msg <= UI::EventId::DialogMiddlePress) {
            Object::InternalPtr<UI::DialogInstance> self(this);
            _ui->BringDialogToFront(&self);
        } else if (msg == UI::EventId::Activated) {
            if (id == kCloseId) {
                Object::InternalPtr<UI::DialogInstance> self(this);
                _ui->CloseDialog(&self);
                return;
            }
            view_.Press(id);   // nothing here is rebuilt by a press, so it acts at once
        }
        Object::InternalPtr<UI::Element> copy = *element;
        UI::DialogInstance::OnElementEvent(&copy, msg, id, c, d, e, userData);
    }

    void OnUpdate(const System::Time& time) override {
        UI::DialogInstance::OnUpdate(time);
        view_.Show();   // a track ends, the clock moves, the game pauses the music itself
        if (!_dragging || Input::Configuration::_singleton == nullptr) return;
        const Input::KeyMap* keyMap = Input::Configuration::_singleton->_keyMap;
        const float scale = _ui->_uiScale;
        const int keyX = static_cast<int>(keyMap->GetValue(0, ToUnderlying(GameKey::MouseX)));
        const int keyY = static_cast<int>(keyMap->GetValue(0, ToUnderlying(GameKey::MouseY)));
        int x = static_cast<int>(static_cast<float>(keyX) * scale) - _dragOffsetX;
        int y = static_cast<int>(static_cast<float>(keyY) * scale) - _dragOffsetY;
        if (x < 0) x = 0;
        if (y < 0) y = 0;
        SetUpperLeft(x, y, false);
        g_x = x;
        g_y = y;
        if (keyMap->GetValue(0, ToUnderlying(GameKey::MouseLeft)) == 0) _dragging = false;
    }

    // Shows the window in front of the others.
    void ToFront() {
        Object::InternalPtr<UI::DialogInstance> self(this);
        _ui->BringDialogToFront(&self);
    }

    void CloseSelf() {
        Object::InternalPtr<UI::DialogInstance> self(this);
        _ui->CloseDialog(&self);
    }

private:
    View view_;
    bool _dragging = false;
    int _dragOffsetX = 0;
    int _dragOffsetY = 0;
};

// ---- the hotkey ----

// The key lives in settings.cfg as `ext.music_controls_hotkey` = the Win32 virtual key code, like the Find
// Buildings key (Persistence::Set, then the settings file is written).
int g_hotkey = kDefaultHotkey;
bool g_hotkeyLoaded = false;

int Hotkey() {
    if (!g_hotkeyLoaded) {
        const ::IO::Persistence* p = ::IO::Persistence::_singleton;
        if (p == nullptr) return g_hotkey;   // settings not read yet: ask again next time
        g_hotkeyLoaded = true;
        int stored = 0;
        if (p->Get("ext", kHotkeySetting, stored) && HotkeyAllowed(stored)) g_hotkey = stored;
    }
    return g_hotkey;
}

bool SetHotkey(int vk) {
    ::IO::Persistence* p = ::IO::Persistence::_singleton;
    if (!HotkeyAllowed(vk) || p == nullptr) return false;
    g_hotkey = vk;
    g_hotkeyLoaded = true;
    p->Set("ext", kHotkeySetting, vk);
    ::Ext::PersistSettings();
    return true;
}

bool g_capturing = false;   // the hotkey button was pressed: the next key becomes the hotkey
std::string g_message;      // what the page says about the last capture; TakeHotkeyMessage hands it over
int g_rejectedIndex = -1;   // a key that was refused: ignored until it is let go

// The game's keyboard input index of a Win32 virtual key (the table the keyboard poller reads), -1 when none.
int KeyIndex(int virtualKey) {
    for (int i = 0; i < Input::Device::kKeyboardInputCount; ++i) {
        if (Input::KeyTables::kIndexToVirtualKey[i] == virtualKey) return i;
    }
    return -1;
}

// KeyMap's device number for the keyboard (inputbindings.cpp: 0 pad, 1 keyboard, 2 mouse)
constexpr int kKeyboardDevice = static_cast<int32_t>(Input::Device::InputDevice::Keyboard);

// The name the controls menu shows for a binding ("Rotate Right"), "" when unknown.
std::string BindingName(int inputId) {
    if (g_gameContainer == nullptr) return std::string();
    UI::String name(g_gameContainer->gameKeys, inputId);
    System::String text(name.operator System::String());
    return text._data != nullptr ? std::string(text._data) : std::string();
}

// While capturing: the first allowed key held becomes the hotkey, unless the game binds it already (the
// controls menu's own "already bound" check), the Find Buildings window or an extension on the Enhanced tab has
// it; Esc gives up. Returns true when it handled a key.
bool CaptureKey(const Input::Device* device, const Input::KeyMap* keyMap) {
    if (g_rejectedIndex >= 0 && device->_keyboard[g_rejectedIndex].value == 0) g_rejectedIndex = -1;
    for (int i = 0; i < Input::Device::kKeyboardInputCount; ++i) {
        if (device->_keyboard[i].value == 0 || i == g_rejectedIndex) continue;
        const int vk = Input::KeyTables::kIndexToVirtualKey[i];
        if (vk == Platform::Input::kVkEscape) {
            g_capturing = false;
            g_message = "Hotkey not changed.";
            return true;
        }
        if (!HotkeyAllowed(vk)) continue;
        if (vk == BuildingFinder::Hotkey() && ::Ext::Ext().building_finder) {
            g_rejectedIndex = i;
            g_message = HotkeyName(vk) + " opens the favorites window. Try another.";
            return true;
        }
        const int taken = vk == Hotkey() ? -1 : keyMap->GetIdForDeviceInput(kKeyboardDevice, i);
        if (taken >= 0) {
            g_rejectedIndex = i;
            const std::string by = BindingName(taken);
            g_message = HotkeyName(vk) + " is taken" + (by.empty() ? std::string() : " by " + by) +
                        ". Try another.";
            return true;
        }
        if (const char* extension = OwnKey::ExtensionWith(vk)) {
            g_rejectedIndex = i;
            g_message = HotkeyName(vk) + " is taken by " + extension + ".";   // the page has no room for more
            return true;
        }
        const bool saved = SetHotkey(vk);
        g_capturing = false;
        g_message = "Hotkey is now " + HotkeyName(vk) + (saved ? "." : " (not saved).");
        return true;
    }
    return false;
}

}  // namespace

void OpenPlayerWindow(UI::UserInterface* ui) {
    if (ui == nullptr) return;
    if (g_open != nullptr) {
        g_open->ToFront();
        return;
    }
    const UI::Dialog* rsc = LoadDialog();
    if (rsc == nullptr) return;
    void* mem = System::MemoryAllocator::MemAlloc(sizeof(PlayerWindow), 8);
    if (mem == nullptr) return;
    PlayerWindow* dlg = ::new (mem) PlayerWindow(ui, rsc);
    dlg->SetUpperLeft(g_x, g_y, false);
    Object::InternalPtr<UI::DialogInstance> ref(dlg);
    ui->AddDialog(&ref);   // dispatches OnOpened
}

void BeginHotkeyCapture() {
    g_capturing = true;
    g_rejectedIndex = -1;
    g_message.clear();
}

std::string TakeHotkeyMessage() {
    std::string m;
    m.swap(g_message);
    return m;
}

bool HotkeyCapturing() { return g_capturing; }

std::string HotkeyLabel() {
    return g_capturing ? "Press a key..." : "Player Window Hotkey: " + HotkeyName(Hotkey());
}

void BeginFrame(UI::UserInterface* ui) {
    static bool wasDown = false;
    const Input::Configuration* cfg = Input::Configuration::_singleton;
    const Input::Device* device = Input::Device::_singleton;
    // the row is off: the window goes, and the key does nothing
    if (!::Ext::Ext().music_controls) {
        if (g_open != nullptr) g_open->CloseSelf();
        wasDown = false;
        g_capturing = false;
        return;
    }
    const int index = KeyIndex(Hotkey());
    if (ui == nullptr || index < 0 || cfg == nullptr || cfg->_keyMap == nullptr || device == nullptr) {
        wasDown = false;
        g_capturing = false;
        return;
    }
    // while a text box has the focus the keyboard bindings are suspended (EditElement's latch): typing an "m"
    // in a text box must not open the window
    const bool typing = cfg->_keyMap->_suspendCount > 0;
    if (g_capturing && !typing) {
        wasDown = true;   // the key that was just chosen is still down: it must not toggle the window
        if (CaptureKey(device, cfg->_keyMap)) return;
    }
    // the pause menu (or any dialog that stops the game) is up: the key does nothing, and one held down
    // through its closing must not toggle the window afterwards
    const bool paused = ui->PausesGame();
    // the favorites window's key wins when the two are the same key (set before this one existed)
    const bool shared = ::Ext::Ext().building_finder && Hotkey() == BuildingFinder::Hotkey();
    const bool down = !typing && !shared && device->_keyboard[index].value != 0;
    if (down && !wasDown && !paused) {
        if (g_open != nullptr) {
            g_open->CloseSelf();
        } else {
            OpenPlayerWindow(ui);
        }
    }
    wasDown = down;
}

}  // namespace MusicControls
}  // namespace Ext
