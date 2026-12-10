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

UNIT_TEST(ext_minimap_resize_size_fits_the_screen) {
    // the room is the UI's side less the window's frame: 1080p at a UI scale of 1.5 is 720 units high
    CHECK(RoomAlong(720, 192 + 90, 192) == 630);
    CHECK(RoomAlong(0, 282, 192) == kNoRoom);          // no UI size yet
    CHECK(RoomAlong(720, 0, 192) == kNoRoom);          // the window is not laid out yet
    CHECK(RoomAlong(720, 282, 0) == kNoRoom);          // nor the picture
    CHECK(Clamp(1024, 192, 630) == 630);               // a drag that would run past the screen edge
    CHECK(Clamp(400, 192, 630) == 400);                // room to spare: the size stays
    CHECK(Clamp(1024, 192, kNoRoom) == kMaxSize);      // room unknown: the fixed limit alone
    CHECK(MaxFor(192, 100) == 192);                    // a screen too small never takes a window below its own size
    CHECK(MaxFor(370, 100) == 370);
    CHECK(MaxFor(1500, 900) == 1500);                  // a mod's bigger window stays as it was made
    CHECK(MaxFor(192, 50) == 192);
    CHECK(Clamp(50, 192, 630) == kMinSize);            // the floor is the same
    CHECK(DraggedSize(192, 800, 800, 192, 500) == 500);
    CHECK(DraggedSize(300, -20, -20, 192, 500) == 280);
}

UNIT_TEST(ext_minimap_resize_stored_size_is_cut_to_the_screen) {
    CHECK(FromSetting(1024, 192, 630) == 630);         // saved on a big screen, opened on a small one
    CHECK(FromSetting(400, 192, 630) == 400);
    CHECK(FromSetting(0, 192, 100) == 192);            // none of the user's own: the window's size, as made
    CHECK(FromSetting(99999, 192, 630) == 192);        // a bad file is still a bad file
    CHECK(FromSetting(300, 192, 150) == 192);          // so little room the window's own size is all there is
}

UNIT_TEST(ext_minimap_resize_grip_is_finger_sized_on_touch) {
    CHECK(GripSide(false, 40) == kGripDrawn);
    CHECK(GripSide(true, 40) == 40);
    CHECK(GripSide(true, 10) == kGripDrawn);           // never smaller than it is drawn
    CHECK(kGripSlack > 0);
}

UNIT_TEST(ext_minimap_resize_double_press_resets) {
    CHECK(IsDoublePress(150, 0, 0));
    CHECK(IsDoublePress(kDoubleMs, 3, -3));
    CHECK(!IsDoublePress(kDoubleMs + 1, 0, 0));        // too slow: two single presses
    CHECK(!IsDoublePress(-1, 0, 0));                   // no press before
    CHECK(!IsDoublePress(100, kDoubleSlop + 1, 0));    // the second one landed elsewhere
    CHECK(!IsDoublePress(100, 0, -(kDoubleSlop + 1)));
}

UNIT_TEST(ext_minimap_resize_drag_stays_in_limits) {
    CHECK(DraggedSize(192, -1000, -1000, 192) == kMinSize);
    CHECK(DraggedSize(700, 1000, 1000, 192) == kMaxSize);
    CHECK(DraggedSize(1000, 20, 20, 1000) == 1020);
    CHECK(DraggedSize(1000, -20, -20, 1000) == 980);     // a 1000 window is not pulled down to a limit
}
