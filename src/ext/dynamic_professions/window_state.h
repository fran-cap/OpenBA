// ============================================================================
// src/ext/dynamic_professions/window_state.h -- the Professions window's per-town state and its host record
// ============================================================================
// NOT RETAIL. DESIGN.md "Host records". Retail keeps an open utility window in the save (PlayerToolManager's
// pinned set), and an extension window cannot be a member of that set: its key is a retail template path in
// retail's part of the save. The same facts live in the save tail as the host record `professions`: whether
// the window is open, and where. Like retail's record it stays when the window is closed, so a reopened
// window comes back where it was.
//
// Plain state only: the save worker encodes it (savetail.h, ENCODE RUNS ON THE SAVE WORKER). The window
// (professions_window.cpp) writes it from the UI thread, never during a frozen update.
// Standard C++ (tests/unit/ext_savetail_test.cpp links it).
// ============================================================================
#pragma once

#include <cstdint>

#include "ext/savetail.h"

namespace Ext {
namespace DynamicProfessions {

struct WindowState {
    bool    open = false;   // reopened with the town (PlayerToolManager::Startup's EXT SEAM)
    int32_t x    = 80;      // the upper-left corner, in the UI's scaled pixels, as SetUpperLeft takes it
    int32_t y    = 120;
};

// This town's window state (defaults for a new game).
WindowState& SavedWindow();

// The host record `professions` (host_codecs.cpp). Wire format v1 (little-endian): u8 open, i32 x, i32 y.
const SaveTail::HostCodec& WindowCodec();

}  // namespace DynamicProfessions
}  // namespace Ext
