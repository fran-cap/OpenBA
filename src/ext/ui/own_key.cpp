// src/ext/ui/own_key.cpp -- own_key.h
#include "ext/ui/own_key.h"

#include "ext/building_finder/finder_math.h"
#include "ext/ui/key_state.h"

#include "Game/inputbindings.h"
#include "input/Device.h"
#include "input/Input.h"
#include "platform_input.h"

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

bool Allowed(int vk) { return vk == 0 || BuildingFinder::HotkeyAllowed(vk); }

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

int PressedNow(int vk) {
    const Input::Device* device = Input::Device::_singleton;
    const int index = vk != 0 ? KeyState::Index(vk) : -1;
    if (device == nullptr || !KeyState::Pressed(*device, index)) return -1;
    return KeyState::Ctrl().Down(*device) || KeyState::Alt().Down(*device) ? -1 : index;
}

bool IsCameraView(int index, int view) { return index >= 0 && GameKeyOn(index) == ToUnderlying(GameKey::Camera0) + view; }

bool EscapeDown() {
    const Input::Device* device = Input::Device::_singleton;
    static const int escape = KeyState::Index(Platform::Input::kVkEscape);
    return device != nullptr && escape >= 0 &&
           (device->_keyboard[escape].pressed || device->_keyboard[escape].value != 0);
}

}  // namespace OwnKey
}  // namespace Ext
