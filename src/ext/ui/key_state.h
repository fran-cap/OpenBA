// src/ext/ui/key_state.h -- the keyboard's state by Win32 virtual key, for the extensions that read it
//
// NOT RETAIL. The game's own keys go through Input::KeyMap, which knows neither Ctrl nor the letter a key
// types in the player's layout.
#pragma once

#include "input/Device.h"
#include "input/input_key_tables.h"
#include "platform_input.h"   // Platform::Input::LayoutCharacter
#include "ext/ui/key_character.h"

#include <algorithm>
#include <cstdint>
#include <iterator>

namespace Ext {
namespace KeyState {

// The game's keyboard input index of a Win32 virtual key (input_key_tables.h), -1 when none.
inline int Index(int virtualKey) {
    for (int i = 0; i < Input::Device::kKeyboardInputCount; ++i) {
        if (Input::KeyTables::kIndexToVirtualKey[i] == virtualKey) return i;
    }
    return -1;
}

// The three keys of a modifier: either one, the left one, the right one.
struct Modifier {
    int index[3];
    Modifier(int any, int left, int right) : index{ Index(any), Index(left), Index(right) } {}

    bool Down(const Input::Device& device) const {
        return std::any_of(std::begin(index), std::end(index),
                           [&](int i) { return i >= 0 && device._keyboard[i].value != 0; });
    }
};

inline const Modifier& Ctrl() {
    static const Modifier keys(0x11, 0xa2, 0xa3);
    return keys;
}
inline const Modifier& Alt() {
    static const Modifier keys(0x12, 0xa4, 0xa5);
    return keys;
}

inline bool Pressed(const Input::Device& device, int index) {
    return index >= 0 && device._keyboard[index].pressed;
}

// The small letter (or the digit) that a virtual key types in the player's layout, 0 when it types none.
inline char Letter(int virtualKey) {
    char place = '\0';
    if (virtualKey >= 'A' && virtualKey <= 'Z') place = static_cast<char>(virtualKey - 'A' + 'a');
    if (virtualKey >= '0' && virtualKey <= '9') place = static_cast<char>(virtualKey);
    const char c = Character(Platform::Input::LayoutCharacter(virtualKey, false), place);
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}

}  // namespace KeyState
}  // namespace Ext
