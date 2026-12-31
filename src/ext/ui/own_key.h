// src/ext/ui/own_key.h -- a key of an extension's own, on the map
//
// NOT RETAIL. The game's keys are Input::KeyMap's. An extension's key is a Win32 virtual key code the player picks
// on the Enhanced tab (enhanced_tab/key_row.h) and that is kept in settings.cfg; 0 is none.
#pragma once

#include <string>

namespace Ext {
namespace OwnKey {

bool Allowed(int vk);       // a letter, a digit, F1 to F12, or none
std::string Name(int vk);   // what is printed on it in the player's layout: "C"

// The camera view keys may be an extension's too (C and X are two), and the extension wins. Any other key the
// game uses may not.
bool TakenByGame(int vk);

// The keyboard input index of `vk` when it went down in this frame without Ctrl or Alt, else -1.
int PressedNow(int vk);

// Whether the keyboard input `index` is the key of the saved camera view `view` (0 to 4).
bool IsCameraView(int index, int view);

// Whether Esc is down, for a tool that Esc puts away before it opens the pause menu.
bool EscapeDown();

}  // namespace OwnKey
}  // namespace Ext
