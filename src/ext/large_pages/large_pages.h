#pragma once
// src/ext/large_pages/large_pages.h -- ext.large_pages (class A, next start, default OFF)
//
// NOT RETAIL (docs/extensions/handins/LARGEPAGES.md). The engine heap on 2 MB pages where the system
// gives them. The platform half is Platform::LargePages (src/platform/common/platform_large_pages.h);
// this one decides at boot whether to ask for them, and words the row's state for the player.
//
// WHEN. The heap's range is reserved by the first statement of Engine::Startup, before the engine has a
// command line or a settings map. So Boot reads settings.cfg itself (IO::SettingsStore, which needs no
// engine allocator, as sys.cpu_limit does) and resolves it with the registry's own rules: the command
// line's /profile, then the settings' profile, then ext.large_pages. A toggle is for the next start.

#include <string>

#include "io/settings_file.h"
#include "platform_large_pages.h"

namespace Ext { namespace LargePages {

// Game::RunGameMain, before Engine::Startup: Platform::LargePages::Request when the row is on.
void Boot(const char* cmdLine);

// One [LargePages] line saying what the heap got; nothing when it was not asked for. From
// Ext::InitFromSettings, once the heap is in use.
void Report();

// The value of the command line's /profile switch, by Configuration::ParseCommand / ParseValue's
// syntax ("" when absent; the first one wins, as in SetCommandLine's map). A /profile in <root>cmd.txt
// is not seen here: the engine reads that file later, from the heap this decides about.
std::string ProfileOf(const char* cmdLine);

// Whether these settings and this command line turn the row on.
bool WantedBy(const IO::SettingsFile::Entries& entries, const char* cmdLine);

// The row's state line and the toggle's tool tip in the Extensions dialog, as keys of
// Dialog/ExtensionsStringTable.rsc. `now` is what this run's heap has, `on` the check box.
struct RowText {
    const char* state;
    const char* tip;
};
RowText TextFor(Platform::LargePages::State now, bool on);

// The dialog's call: true, with `text` filled, when `id` is this row.
bool RowTextOf(const char* id, bool on, RowText& text);

}}  // namespace Ext::LargePages
