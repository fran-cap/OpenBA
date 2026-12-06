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

// The largest size for a window made with `own`: kMaxSize, or its own when a mod made it bigger than that.
inline int32_t MaxFor(int32_t own) { return own > kMaxSize ? own : kMaxSize; }

inline int32_t Clamp(int32_t size, int32_t own) {
    const int32_t max = MaxFor(own);
    return size < kMinSize ? kMinSize : (size > max ? max : size);
}

// The size a stored setting means for a window made with `own`: `own` when the setting is 0 (none of the
// user's own) or out of range (a bad file), else the setting.
inline int32_t FromSetting(int32_t stored, int32_t own) {
    return (stored < kMinSize || stored > MaxFor(own)) ? own : stored;
}

// What to store for `size` in a window made with `own`: 0 for its own size, so the next window starts as it
// was made.
inline int32_t ToSetting(int32_t size, int32_t own) { return size == own ? 0 : size; }

// The size after a drag. The grip is at the lower right, so moving right (dx > 0) and down (dy > 0) grows the
// picture; the picture is square, so the two movements are averaged.
inline int32_t DraggedSize(int32_t startSize, int32_t dx, int32_t dy, int32_t own) {
    return Clamp(startSize + (dx + dy) / 2, own);
}

}  // namespace MinimapResize
}  // namespace Ext
