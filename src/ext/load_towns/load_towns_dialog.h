#pragma once
// ============================================================================
// src/ext/load_towns/load_towns_dialog.h -- ext.load_towns: the Load screen's town list
// ============================================================================
// NOT RETAIL. docs/extensions/handins/LOADTOWNS.md. While ext.load_towns is on, the Load screen
// (not the Save screen) shows a column of towns on the left and only the saves of the chosen town
// on the right. A town is the set of saves with an equal description (the name the game shows
// under each thumbnail). The first town is the one with the newest save; an "All saves" button
// shows every save. Selecting, loading and deleting work on the same save indexes as before.
// With the row off, or when the extension's resource does not load, the game's own page is used
// and nothing here changes anything.
// ============================================================================

#include <cstdint>

class SaveLoadDialog;

namespace Ext {
namespace LoadTowns {

constexpr int32_t kTownButtonBase = 100000;   // the town buttons' ids; save thumbnails are saveIndex + 4

// SaveLoadDialog::OnOpened, after the dialog's own setup: build the page and point the dialog's table at it.
void Opened(SaveLoadDialog* dialog);

// The page of mainPage that shows the saves: 1 (the game's) or the extension's.
int SelectPage(SaveLoadDialog* dialog);

// SaveLoadDialog::PopulateFileList, first: reads the save list, works out the towns, rebuilds the
// town buttons and the list of saves to show. A dialog the extension does not serve shows every
// save.
void Refresh(SaveLoadDialog* dialog);

// How many saves the table shows, and the save index shown in table slot `slot` (identity when not served).
int ShownCount(SaveLoadDialog* dialog);
int SaveAt(SaveLoadDialog* dialog, int slot);

// SaveLoadDialog::OnElementEvent for a button press. True when the id is a town button (the filter
// changed; the caller must call PopulateFileList).
bool Button(SaveLoadDialog* dialog, int32_t id);

}  // namespace LoadTowns
}  // namespace Ext
