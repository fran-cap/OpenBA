#pragma once
// ============================================================================
// src/ext/map_preview/map_preview_dialog.h -- ext.map_preview: the New Game dialog's preview panel
// ============================================================================
// NOT RETAIL. docs/extensions/handins/MAPPREVIEW.md. While ext.map_preview is on, a panel is added to the New
// Game dialog in use (the game's or a mod's): a picture of the terrain for the chosen terrain type, size and
// seed, with a caption, to the right of the table. Previous seed and Next seed buttons are added to the seed
// row. The picture follows the dialog's choices on its own: it is made on a second thread a moment after
// they stop changing (the dialog stays usable, the caption shows a spinner), and kept, so going back to a
// choice already seen is instant.
// ============================================================================

#include <cstdint>

class NewGameDialog;

namespace Ext {
namespace MapPreview {

// The dialog's own buttons are 0 to 4, Custom maps' 20 and 21.
constexpr int32_t kPrevSeedButtonId = 23;
constexpr int32_t kNextSeedButtonId = 24;

// NewGameDialog::OnOpened, after the dialog's own setup: add the panel and number its buttons.
void NewGamePreviewOpened(NewGameDialog* dialog);

// NewGameDialog::OnElementEvent for a button press. True when the id is one of ours (the press is handled).
// No button of the dialog waits for a picture being made: the world build that Ok starts waits for it
// itself, on the loader thread (WorldGeometry::BuildTerrain), Load and Clear change only the pending slot,
// which the picture's thread does not read (it has its own copy of the map), and Cancel leaves it running
// (it is kept for the next time the dialog opens). The exit waits (game_main.cpp).
bool NewGamePreviewButton(NewGameDialog* dialog, int32_t id);

// NewGameDialog::OnUpdate, every frame: takes a finished picture, and starts the next one once the dialog's
// choices have stayed as they are for a moment.
void NewGamePreviewUpdate(NewGameDialog* dialog);

}  // namespace MapPreview
}  // namespace Ext
