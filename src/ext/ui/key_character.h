// src/ext/ui/key_character.h -- the character a key types in the player's layout (NOT RETAIL; standard C++ only)
#pragma once

#include <cstdint>

namespace Ext {
namespace KeyState {

// `layout` is what the player's keyboard layout has on the key (Platform::Input::LayoutCharacter; 0: the system
// does not know), `place` what the game's own table has for its place on a US keyboard. A layout without Latin
// letters (Greek, Cyrillic) gives the letter of the place, so that a shortcut still works.
inline char Character(uint32_t layout, char place) {
    if (layout == 0) return place;
    if (layout < 0x80) return static_cast<char>(layout);
    const bool letter = (place >= 'a' && place <= 'z') || (place >= 'A' && place <= 'Z');
    return letter ? place : '\0';
}

}  // namespace KeyState
}  // namespace Ext
