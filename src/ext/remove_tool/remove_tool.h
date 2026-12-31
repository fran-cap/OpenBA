#pragma once
// ============================================================================
// src/ext/remove_tool/remove_tool.h -- ext.remove_tool (class A, off by default)
// ============================================================================
// NOT RETAIL. docs/extensions/handins/REMOVETOOL.md. One key (X until the player changes it) takes a removal tool
// in the hand that removes what the drag starts on: buildings only, roads only, or trees, stone and iron only. It
// is the game's own removal tools, the one for the tile under the mouse at a time.
// ============================================================================

class PlayerToolManager;

namespace Ext {
namespace RemoveTool {

// PlayerToolManager::UpdateHotkeys, before the current tool reads its keys: reads the key, and gives the player
// the removal tool for what is under the mouse while no drag runs. `onMap`: no dialog holds the mouse.
void ReadHotkeys(PlayerToolManager& tools, bool onMap);
// Whether the key of saved camera view `view` (0 to 4) was this extension's in this frame.
bool OwnsCameraKey(int view);
// PlayerToolManager::SelectTool, before it picks: what is in the hand from then on is the player's own choice, also when
// it is the same tool, and no longer follows the mouse. A tool this extension selects is claimed after the call.
void LetGo();
// The toolbar's menu button, before it opens the pause menu: with this tool in the hand the game's Cancel key (Esc)
// puts it away instead.
bool TakesEscape(PlayerToolManager& tools);

}  // namespace RemoveTool
}  // namespace Ext
