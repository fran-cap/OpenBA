// src/ext/ui/own_key.cpp -- own_key.h
#include "ext/ui/own_key.h"

#include "ext/registry.h"
#include "ext/ui/key_state.h"

#include "Game/inputbindings.h"
#include "input/Device.h"
#include "input/Input.h"

#include <cstdint>

namespace Ext {
namespace OwnKey {

namespace {

// The game's binding on a keyboard input, -1 when none.
int GameKeyOn(int index) {
    const Input::Configuration* input = Input::Configuration::_singleton;
    if (index < 0 || input == nullptr) return -1;
    return input->_keyMap->GetIdForDeviceInput(static_cast<int32_t>(Input::Device::InputDevice::Keyboard), index);
}

}  // namespace

std::string Name(int vk) {
    const char letter = vk >= 'A' && vk <= 'Z' ? KeyState::Letter(vk) : '\0';
    if (letter >= 'a' && letter <= 'z') return std::string(1, static_cast<char>(letter - 'a' + 'A'));
    return BuildingFinder::HotkeyName(vk);
}

bool TakenByGame(int vk) {
    const int id = vk != 0 ? GameKeyOn(KeyState::Index(vk)) : -1;
    const int view = id - ToUnderlying(GameKey::Camera0);
    return id >= 0 && (view < 0 || view >= 5);
}

const char* ExtensionWith(int vk) {
    for (const char* id : kValueKeys) {
        const ValueKey* key = FindValueKey(id);
        const Entry* row = key != nullptr ? FindEntry(key->owner) : nullptr;
        if (vk != 0 && row != nullptr && Active(*row) && Value(*key) == vk) return row->displayName;
    }
    return nullptr;
}

int PressedNow(int vk) {
    const Input::Device* device = Input::Device::_singleton;
    const int index = vk != 0 && Allowed(vk) ? KeyState::Index(vk) : -1;
    if (device == nullptr || !KeyState::Pressed(*device, index) || TakenByGame(vk)) return -1;
    return KeyState::Ctrl().Down(*device) || KeyState::Alt().Down(*device) ? -1 : index;
}

bool IsCameraView(int index, int view) { return index >= 0 && GameKeyOn(index) == ToUnderlying(GameKey::Camera0) + view; }

bool CancelPressed() {
    const Input::Configuration* input = Input::Configuration::_singleton;
    return input != nullptr && input->_keyMap->Pressed(0, ToUnderlying(GameKey::Cancel));
}

}  // namespace OwnKey
}  // namespace Ext
