// src/ext/ui/own_key.h -- a key of an extension's own, on the map
//
// NOT RETAIL. The game's keys are Input::KeyMap's. An extension's key is a Win32 virtual key code the player picks
// on the Enhanced tab (enhanced_tab/key_row.h) and that is kept in settings.cfg; 0 is none.
#pragma once

#include "ext/building_finder/finder_math.h"   // HotkeyAllowed

#include <string>

namespace Ext {
namespace OwnKey {

// The valued keys of the registry that are such a key.
inline constexpr const char* kValueKeys[] = { "remove_tool_key" };

// A letter, a digit, F1 to F12, or none. settings.cfg can hold any other number: it is no key.
inline bool Allowed(int vk) { return vk == 0 || BuildingFinder::HotkeyAllowed(vk); }
std::string Name(int vk);   // what is printed on it in the player's layout: "C"

// The camera view keys may be an extension's too (C and X are two), and the extension wins. Any other key the
// game uses may not.
bool TakenByGame(int vk);

// The name of the extension that is on and has `vk` for its key on the Enhanced tab, null when none.
const char* ExtensionWith(int vk);

// The keyboard input index of `vk` when it went down in this frame without Ctrl or Alt, else -1. A key that is not
// allowed is never pressed, nor one the game got on its Input tab since the player chose it here.
int PressedNow(int vk);

// Whether the keyboard input `index` is the key of the saved camera view `view` (0 to 4).
bool IsCameraView(int index, int view);

// Whether the game's Cancel key (Esc until the player changes it) went down in this frame.
bool CancelPressed();

}  // namespace OwnKey
}  // namespace Ext
