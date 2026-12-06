#pragma once
// ============================================================================
// src/ext/farming_info/farming_info_tab.h -- ext.farming_info: a Farming tab in the Town Hall window
// ============================================================================
// NOT RETAIL. docs/extensions/handins/FARMINGINFO.md. Class A: it reads the town and draws a tab, nothing
// in the simulation reads it and nothing of it is saved.
//
// The Town Hall window (Dialog/TownHall.rsc, TownHallUI) gets one more tab after the game's own (and after
// the Storage tab when that is on), in place of the game's Trade Items tab (hidden): every crop, orchard tree
// and livestock in three sections, whether the town owns it, how many fields hold it, the squares they cover
// and what stands on them (plants, trees, animals), with a Go button on each row that moves the view to the
// next field of that kind. The tab is added the way the
// Storage tab is (storage_metrics/townhall_tab.cpp), and has the same seams in
// src/game/Dialog/townhallui.cpp, each a no-op while the row is off:
//   OnCreated            TownHallCreated
//   OnUpdate             TownHallUpdate
//   OnSerializeSettings  SavedTab (the window records the tab as a tab retail has)
//   OnElementEvent       Button (the Go buttons)
//   ~TownHallUI          TownHallClosed
// ============================================================================

#include <cstdint>

class TownHallUI;
namespace UI {
class TabElement;
}

namespace Ext {
namespace FarmingInfo {

constexpr int32_t kGoButtonBase = 0x30000;   // the Go buttons' element ids, plus the row index
constexpr int32_t kFoldButtonBase = 0x30F00; // the section fold buttons' ids, plus the section (a Category)
constexpr int32_t kOnlyOwnedId = 0x30F10;    // the "only the types in my town" check box

void TownHallCreated(const TownHallUI* hall, UI::TabElement* tabs);
void TownHallUpdate(const TownHallUI* hall);
void TownHallClosed(const TownHallUI* hall);

// A Go button press (element id from kGoButtonBase on). True when the id was ours.
bool Button(TownHallUI* hall, int32_t id);

// The tab index the window's settings record for `tab`: an added tab is written as the first tab, so the
// record never names a tab the game without the extension does not have.
int32_t SavedTab(const TownHallUI* hall, int32_t tab);

}  // namespace FarmingInfo
}  // namespace Ext
