// ============================================================================
// tests/unit/ext_minimap_resize_test.cpp -- ext.minimap_resize: the rules in minimap_resize.h
// ============================================================================
#include "unit.h"
#include "ext/minimap_resize/minimap_resize.h"

using namespace Ext::MinimapResize;

UNIT_TEST(ext_minimap_resize_clamps) {
    CHECK(Clamp(50, kRetailSize) == kMinSize);
    CHECK(Clamp(4000, kRetailSize) == kMaxSize);
    CHECK(Clamp(300, kRetailSize) == 300);
    CHECK(Clamp(kMinSize, kRetailSize) == kMinSize && Clamp(kMaxSize, kRetailSize) == kMaxSize);
    CHECK(Clamp(1500, 1500) == 1500);          // a window a mod made bigger than the limit may stay as it is
    CHECK(Clamp(4000, 1500) == 1500);
    CHECK(Clamp(50, 1500) == kMinSize);
}

UNIT_TEST(ext_minimap_resize_setting_means_the_windows_own_size_when_zero) {
    CHECK(FromSetting(0, 192) == 192);
    CHECK(FromSetting(0, 370) == 370);         // every window starts as it was made
    CHECK(FromSetting(0, 1000) == 1000);
    CHECK(FromSetting(-5, 370) == 370);
    CHECK(FromSetting(99999, 370) == 370);     // a bad file
    CHECK(FromSetting(100, 550) == 550);       // below the minimum: not a size
    CHECK(FromSetting(400, 192) == 400);
    CHECK(FromSetting(400, 1000) == 400);      // the user's own size wins in every window
    CHECK(kRetailSize == 192);
}

UNIT_TEST(ext_minimap_resize_stores_zero_for_the_windows_own_size) {
    CHECK(ToSetting(370, 370) == 0);           // a reset to the window's own size clears the setting
    CHECK(ToSetting(192, 370) == 192);         // 192 is a size of the user's own in a 370 window
    CHECK(ToSetting(300, 192) == 300);
}

UNIT_TEST(ext_minimap_resize_drag_grows_right_and_down) {
    CHECK(DraggedSize(192, 40, 40, 192) == 232);
    CHECK(DraggedSize(192, -40, -40, 192) == 152);
    CHECK(DraggedSize(192, 60, 0, 192) == 222);     // the two movements are averaged
    CHECK(DraggedSize(192, 0, 0, 192) == 192);
}

UNIT_TEST(ext_minimap_resize_drag_stays_in_limits) {
    CHECK(DraggedSize(192, -1000, -1000, 192) == kMinSize);
    CHECK(DraggedSize(700, 1000, 1000, 192) == kMaxSize);
    CHECK(DraggedSize(1000, 20, 20, 1000) == 1020);
    CHECK(DraggedSize(1000, -20, -20, 1000) == 980);     // a 1000 window is not pulled down to a limit
}
