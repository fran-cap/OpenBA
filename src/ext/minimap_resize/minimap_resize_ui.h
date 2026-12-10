#pragma once
// ============================================================================
// src/ext/minimap_resize/minimap_resize_ui.h -- ext.minimap_resize: the grip on the map window
// ============================================================================
// NOT RETAIL. docs/extensions/handins/MINIMAPRESIZE.md. Class A: presentation only; the size is a per-user
// setting (ext.minimap_size in settings.cfg), nothing is saved in a town. With the row on, the map window
// (the toolbar's Map utility, Dialog/Map.rsc, MapUI) gets a small grip in the lower right corner of the
// picture: drag it to make the picture bigger or smaller (it stays square), double-click or double-tap it
// (or press it with the right button) to go back to the size the window was made with (192 in the game's
// Map.rsc; a mod's map window has its own, MegaMod's are 128 to 1000). The size is cut to the room the
// screen leaves; under ext.phone_menu / ext.touch_mode the grip is a finger's size. The window's click
// handling already works from the picture's layout size, so a click or drag on a resized map still moves the
// camera to the right place. The seams are in src/game/Dialog/mapui.cpp and MapUI.h, each a no-op while the
// row is off.
// ============================================================================

#include <cstdint>

class MapUI;
namespace UI {
class Element;
enum class EventId : int32_t;
}

namespace Ext {
namespace MinimapResize {

constexpr int32_t kGripId = 1001;   // the grip's element id; the overlay picture's own is 1000

// MapUI::OnCreated, after the picture is set up: size the picture to the setting and add the grip.
void MapOpened(MapUI* map);

// MapUI::OnUpdate, each frame: follow the mouse while the grip is held.
void MapUpdate(MapUI* map);

// MapUI::OnElementEvent. True when the event was the grip's (a left press starts a drag; a right press
// resets), or the map picture's own press that landed on the grip (it is not a click on the map).
bool MapEvent(MapUI* map, UI::EventId msg, int32_t id, int32_t x, int32_t y);

// True while the map window `map` has a size of the user's own (the grip moved it off the size it was made
// with). The Map data views window, which otherwise fits the map to its button column every frame, leaves the
// picture alone then.
bool UserSized(const MapUI* map);

// The size the map window `map` was made with, before the stored size was applied; `seen` (the picture's size
// now) when this extension serves no such window. The Map data views window takes it as the map's own side,
// so a right click on the grip, which goes back to that size, is not undone by the next fit.
int32_t MadeSize(const MapUI* map, int32_t seen);

}  // namespace MinimapResize
}  // namespace Ext
