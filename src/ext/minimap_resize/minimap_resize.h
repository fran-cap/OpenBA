#pragma once
// ============================================================================
// src/ext/minimap_resize/minimap_resize.h -- ext.minimap_resize: the pure rules (no engine types)
// ============================================================================
// NOT RETAIL. docs/extensions/handins/MINIMAPRESIZE.md. The map window (Dialog/Map.rsc, MapUI) shows the
// minimap as a fixed 192 x 192 picture (a mod's map window has its own size: MegaMod's are 128, 370, 550 and
// 1000). With the row on, a grip in the picture's lower right corner is dragged to make the picture bigger or
// smaller (it stays square, as the map is); the size is kept in settings.cfg, and 0 there means no size of
// the user's own: every window then keeps the size it was made with. These rules need no engine types: the
// limits, the clamp, the setting and the size a drag gives.
// ============================================================================

#include <cstdint>

namespace Ext {
namespace MinimapResize {

constexpr int32_t kRetailSize = 192;   // Dialog/Map.rsc's own imageMap, imageOverlay and frustum size
constexpr int32_t kMinSize = 128;
constexpr int32_t kMaxSize = 1024;     // MegaMod's largest map window is 1000

// `room` of "the screen does not limit it": what the rules are called with when the room is not known.
constexpr int32_t kNoRoom = INT32_MAX;

// The largest size for a window made with `own` where the screen leaves `room` units for the picture (its
// side: the smaller of the UI's width and height, less what the window takes besides the picture): kMaxSize
// or less, never below the size the window was made with (a mod's own layout stays) and never below kMinSize.
// With a bigger `own` than kMaxSize (a mod made it so), its own.
inline int32_t MaxFor(int32_t own, int32_t room = kNoRoom) {
    int32_t max = own > kMaxSize ? own : kMaxSize;
    if (room < max) max = room;
    if (max < own) max = own;
    if (max < kMinSize) max = kMinSize;
    return max;
}

inline int32_t Clamp(int32_t size, int32_t own, int32_t room = kNoRoom) {
    const int32_t max = MaxFor(own, room);
    return size < kMinSize ? kMinSize : (size > max ? max : size);
}

// The room the screen leaves the picture along one side: the UI's extent on that side, less the window's
// frame (everything of the window that is not the picture: its width, or height, less the picture's side).
// `windowExtent` and `picture` must be from the same layout pass (the laid-out sizes, not the size just asked
// for). A window not laid out yet (a 0) says nothing: kNoRoom.
inline int32_t RoomAlong(int32_t uiExtent, int32_t windowExtent, int32_t picture) {
    if (uiExtent <= 0 || windowExtent <= 0 || picture <= 0) return kNoRoom;
    return uiExtent - (windowExtent - picture);
}

// The size a stored setting means for a window made with `own` and a picture room of `room`: `own` when the
// setting is 0 (none of the user's own) or out of range (a bad file), else the setting, cut to what fits
// the screen now.
inline int32_t FromSetting(int32_t stored, int32_t own, int32_t room = kNoRoom) {
    if (stored < kMinSize || stored > (own > kMaxSize ? own : kMaxSize)) return own;
    return Clamp(stored, own, room);
}

// What to store for `size` in a window made with `own`: 0 for its own size, so the next window starts as it
// was made.
inline int32_t ToSetting(int32_t size, int32_t own) { return size == own ? 0 : size; }

// The size after a drag. The grip is at the lower right, so moving right (dx > 0) and down (dy > 0) grows the
// picture; the picture is square, so the two movements are averaged.
inline int32_t DraggedSize(int32_t startSize, int32_t dx, int32_t dy, int32_t own, int32_t room = kNoRoom) {
    return Clamp(startSize + (dx + dy) / 2, own, room);
}

// The grip. Drawn kGripDrawn units square (a corner triangle); a press within kGripSlack units of it hits it
// (as the Professions window's strip does); under ext.phone_menu or ext.touch_mode it is at least the touch
// size, `touchSide` (ext.phone_menu's kTouchSide), so a finger lands on it.
constexpr int32_t kGripDrawn = 14;
constexpr int32_t kGripSlack = 4;

inline int32_t GripSide(bool touch, int32_t touchSide) {
    return (touch && touchSide > kGripDrawn) ? touchSide : kGripDrawn;
}

// A second press on the grip within kDoubleMs (and kDoubleSlop units) of the first goes back to the size the
// window was made with: a phone has no right press. `sinceMs` is the time since the last press on the grip
// (negative when there was none).
constexpr int32_t kDoubleMs = 400;
constexpr int32_t kDoubleSlop = 12;

inline bool IsDoublePress(int32_t sinceMs, int32_t dx, int32_t dy) {
    const int32_t ax = dx < 0 ? -dx : dx;
    const int32_t ay = dy < 0 ? -dy : dy;
    return sinceMs >= 0 && sinceMs <= kDoubleMs && ax <= kDoubleSlop && ay <= kDoubleSlop;
}

}  // namespace MinimapResize
}  // namespace Ext
