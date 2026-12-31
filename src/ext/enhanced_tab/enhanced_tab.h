// src/ext/enhanced_tab/enhanced_tab.h -- the Options dialog's "Enhanced" tab (blocks AOMENU, FAA-MENU)
//
// NOT RETAIL. A fifth tab added at run time to retail's OptionsDialog by UI::TabElement::AddTab
// (docs/extensions/AO.md §6.3, handins/AOSPIKE.md S6 (a)). The tab's button and page are NEW
// objects in Dialog/EnhancedOptions.rsc (loose .crs, tools/ext_resources.sh). The page is the Game
// tab's own scrolling container (Options.rsc:gameOptions) holding a table of rows, so the tab takes
// the retail tabs' room and never widens the dialog: every row must fit the container's viewport
// (labels 200, controls 180, as the retail tabs). Each extension contributes its own rows through a
// Contribution:
//   ambient_occlusion/enhanced_entry.cpp   combo "Ambient occlusion" + slider "AO strength"
//   better_trees/enhanced_entry.cpp        combos "Better trees" and "Natural tree growth" (NATURAL_GROWTH.md)
//   better_water/enhanced_entry.cpp        combo "Better water" Off / Plain / Fancy (BETTERWATER; ext.better_water)
//   winter_ice/enhanced_entry.cpp          combo "Better ice" Off / On (WINTERICE; ext.winter_ice)
//   better_clouds/enhanced_entry.cpp       combo "Better clouds" Off / On / Fancy (BETTERCLOUDS)
//   fancy_terrain/enhanced_entry.cpp       combo "Fancy terrain" Off / On (FANCYTERRAIN; ext.fancy_terrain)
//   depth_of_field/enhanced_entry.cpp      combo "Depth blur" Off / On (DOF.md; ext.depth_of_field)
//   better_camera/enhanced_entry.cpp       combo "Wider zoom" Off / On (next game) (BETTERCAM; class B, the request)
//   camera_angle/enhanced_entry.cpp        slider "Camera angle" 0..100, 50 = retail (CAMERAANGLE; ext.camera_tilt)//   no_fog/enhanced_entry.cpp              slider "Fog distance" 0 (retail) .. 100 (no fog) (NOFOG; ext.fog_distance)
//   map_edge_fade/enhanced_entry.cpp       combo "Map edge fade" Off / On (MAPEDGE; ext.map_edge_fade)
//   sharp_ui/enhanced_entry.cpp            combo "Sharp UI" Off / Text / Text + icons (SHARP_SPRITES)
//   max_shadow_res/enhanced_entry.cpp      combos "Max shadow resolution" and "Adaptive shadow map"
//                                          (SHADOWZOOM; ext.max_shadow_zoom)
//   seamless_loops/enhanced_entry.cpp      combo "Seamless ambient loops"
//   texture_quality/enhanced_entry.cpp     combo "Texture quality" (TEXQUALITY)
//   enhanced_tab/render_scale_entry.cpp    combo "Render scale" (P8; the platform key VideoRenderScale)
//   fps_cap/enhanced_entry.cpp             combo "Frame rate cap" (P8; ext.fps_cap)
//   touch_mode/enhanced_entry.cpp          combos "Touch controls" (TOUCHMODE; ext.touch_mode), "Camera pad",
//                                          "Corner camera buttons" and "Placement bar" (issue #96;
//                                          ext.touch_mode_pad_scale / _camera_buttons / _action_bar_scale)
//   touch_pointer/enhanced_entry.cpp       combo "Touch pointer" (P11b; ext.touch_pointer and its three keys)
//   phone_menu/enhanced_entry.cpp          combo "Screen edge margin" (issue #96; ext.phone_menu_safe_margin)
// The touch and phone rows sit together under a "Touch screen" header row (issue #96): a label row in the one
// page's table (EnhancedOptions.rsc), not a second tab. A sixth tab would need a second page resource, the
// contributions split by page and the last-tab restore taught a fifth index, and the phone's Options dialog
// already fills its width with five tab buttons; the one page already scrolls (ext.phone_menu's touch_scroll).
//   derived_cache/enhanced_entry.cpp       the cache's size + button "Clear cache" (COMPRESSAO)
//   remove_tool/enhanced_entry.cpp         button "Removal key" (REMOVETOOL; ext.remove_tool_key; key_row.h)
// A contribution keeps its own element pointers (found by name in the new page); this file holds
// only the dialog key, never OptionsDialog fields (its sizeof 0x1C0 is retail's, asserted). One
// Options dialog is open at a time (it is modal), so the side state is one slot.
//
// The dialog's arms (src/game/Dialog/optionsdialog.cpp):
//   OnOpened  Open(this, tabOptions)   before the last-tab restore, so tab 4 can be restored
//   OnApply   Apply(this)              every contribution's apply (retail's ApplyVideoSettings
//                                      does not know the tab); OK calls Apply too
//   OnClosed  Close(this)              every contribution forgets its pointers
//   OnElementEvent  OnButton(this, id) a click on an id the dialog does not own (a row's button)
// Cancel needs no arm: nothing is written before Apply, and the next Open re-reads the values.
#pragma once

#include "object/Internal.h"
#include "object/TypeInfo.h"
#include "system/String.h"
#include "ui/Element.h"
#include "ext/ui/find_element.h"   // Ext::FindElement<T>: the contributions find their elements by name

namespace UI {
class TabElement;
class ComboElement;
}

namespace Ext {
namespace EnhancedTab {

struct Contribution {
    const char* name;                    // for diagnostics
    void (*open)(UI::Element* page);     // find the elements by name, fill them from the live values
    void (*apply)();                     // read the elements, write the values (the caller flushes)
    void (*close)();                     // forget the element pointers
    // A button of the row was clicked (its element id, set by `open`): true when it was the row's.
    // Null for a row without buttons. Acts at once (Cancel does not undo it).
    bool (*button)(int32_t elementId);
};

// The contributions (defined beside their extensions).
const Contribution& AmbientOcclusionEntry();
const Contribution& BetterTreesEntry();
const Contribution& SharpUiEntry();      // src/ext/sharp_ui/enhanced_entry.cpp: ext.sharp_ui + ext.sharp_ui_icons
const Contribution& BetterWaterEntry();   // src/ext/better_water/enhanced_entry.cpp: ext.better_water (BETTERWATER)
const Contribution& WinterIceEntry();     // src/ext/winter_ice/enhanced_entry.cpp: ext.winter_ice (WINTERICE)
const Contribution& BetterCloudsEntry();  // src/ext/better_clouds/enhanced_entry.cpp: ext.better_clouds (BETTERCLOUDS)
const Contribution& CalendarNamesEntry(); // calendar_names/enhanced_entry.cpp (CALENDARNAMES)
const Contribution& FancyTerrainEntry();  // src/ext/fancy_terrain/enhanced_entry.cpp: ext.fancy_terrain (FANCYTERRAIN)
const Contribution& DepthOfFieldEntry();  // src/ext/depth_of_field/enhanced_entry.cpp: ext.depth_of_field (DOF.md)
const Contribution& BetterCameraEntry();  // src/ext/better_camera/enhanced_entry.cpp: ext.better_camera, "Wider zoom" (BETTERCAM)
const Contribution& CameraAngleEntry();   // src/ext/camera_angle/enhanced_entry.cpp: ext.camera_angle + ext.camera_tilt (CAMERAANGLE)
const Contribution& FogDistanceEntry();   // src/ext/no_fog/enhanced_entry.cpp: ext.no_fog + ext.fog_distance (NOFOG)
const Contribution& MapEdgeFadeEntry();   // src/ext/map_edge_fade/enhanced_entry.cpp: ext.map_edge_fade (MAPEDGE)
const Contribution& MaxShadowResEntry();
const Contribution& SeamlessLoopsEntry();
const Contribution& TextureQualityEntry();   // src/ext/texture_quality/enhanced_entry.cpp (TEXQUALITY)
const Contribution& RenderScaleEntry();   // src/ext/enhanced_tab/render_scale_entry.cpp: VideoRenderScale (P8)
const Contribution& FpsCapEntry();        // src/ext/fps_cap/enhanced_entry.cpp: ext.fps_cap (P8)
const Contribution& TouchModeEntry();     // src/ext/touch_mode/enhanced_entry.cpp: ext.touch_mode (TOUCHMODE)
const Contribution& TouchPointerEntry();  // src/ext/touch_pointer/enhanced_entry.cpp: ext.touch_pointer (P11b)
const Contribution& PhoneMenuEntry();     // src/ext/phone_menu/enhanced_entry.cpp: ext.phone_menu_safe_margin (issue #96)
const Contribution& DerivedCacheEntry();   // src/ext/derived_cache/enhanced_entry.cpp: size + "Clear cache"
const Contribution& RemoveToolEntry();    // src/ext/remove_tool/enhanced_entry.cpp: ext.remove_tool_key (REMOVETOOL)

// A combo whose item i is the discrete value key `keyId`'s i-th choice (registry.cpp, `ValueKey::choices`):
// Open selects the live value's item; Apply records the chosen item's value when it changed (the caller
// flushes) and logs it under `logTag`. A null combo, an unknown or a range key: nothing.
void OpenChoiceCombo(UI::ComboElement* combo, const char* keyId);
void ApplyChoiceCombo(const UI::ComboElement* combo, const char* keyId, const char* logTag);

// Whether this build offers the tab: always, except under the gate (`/profile:faithful` from the
// command line), whose menus stay exactly retail's (Ext::GateProfileForced). Deliberately NOT a
// row's value: the player turns the extensions ON from this tab.
bool Offered();

// Adds the tab to `tabs` and opens every contribution on the new page. Returns false (and adds
// nothing) when not Offered() or the resources did not load (the loose .crs files are not
// deployed); the dialog then has its four retail tabs.
bool Open(const void* dialog, UI::TabElement* tabs);

// No-op unless `dialog` is the one Open filled. The caller flushes settings.cfg (OnApply's
// WriteSettings).
void Apply(const void* dialog);

// Forgets the element pointers (the dialog is closing). No-op for any other dialog.
void Close(const void* dialog);

// A button click the dialog does not own (OptionsDialog::OnElementEvent, event 0x12): true when a
// contribution's button took it. False for any other dialog.
bool OnButton(const void* dialog, int32_t elementId);

}  // namespace EnhancedTab
}  // namespace Ext
