#pragma once
// ============================================================================
// src/ext/music_controls/music_controls.h -- ext.music_controls (class A, live, default OFF)
// ============================================================================
// NOT RETAIL (docs/extensions/handins/MUSICCONTROLS.md). A Music page in the extension window (the toolbar's
// cog button) with controls for the game's own background music: which track is playing, Previous and Next
// through the game's track list, Random (the game picks the next track itself, by the town's mood and the
// month), Play / Pause, a time bar that seeks, and a player window that a hotkey opens. It works through the
// game's music player (GameUpdateLoop::m_musicPlayer) and audio scene; no retail function is changed, and the
// one seam is the hotkey's per-frame BeginFrame call. Class A: nothing is saved, no sim effect, live. OFF by
// default: it adds a tab to the extension window, which is the player's call.
//
// Main thread only (the page and the game's music update both run there).

#include "ext/music_controls/music_rules.h"

#include <string>

namespace UI { class UserInterface; }

namespace Ext {
namespace MusicControls {

struct Now {
    int count;     // the tracks in the game's list (0 outside a game)
    int index;     // the track played last, 0-based, or -1 when none has played or it is not in the list
    Status status;
    float elapsed; // seconds of the track played so far (the game's clock for the channel); 0 when none plays
    float length;  // the track's length in seconds, or 0 when it is not known
};

// The game's music as it is now.
Now Current();

// Plays track `index` of the game's list at once (the one playing is stopped, a paused channel is resumed).
// The game's own pick takes over again when it ends. False when there is no such track.
bool Play(int index);

// Plays the track `delta` places after the last one (StepIndex). False when there is no music.
bool Step(int delta);
// Restarts the current track at `seconds` into it (clamped to its length); it plays, also when it was paused.
// False when no track has played yet.
bool Seek(float seconds);

// Ends the playing track so the game picks the next one itself. False when there is no music.
bool Shuffle();

// Pauses or resumes the music channel (the game's own pause for sound type 2).
void SetPaused(bool paused);

// The player window (player_window.cpp): the same controls as the Music page in a small window of its own
// that stays on the map. Opens it, or brings it to the front when it is open already.
void OpenPlayerWindow(UI::UserInterface* ui);
// GameUpdateLoop::Update, once per frame: the hotkey (M until changed) that opens or closes the player
// window; with the row off it closes the window.
void BeginFrame(UI::UserInterface* ui);
// The hotkey button on the Music page: the next key pressed on the map becomes the hotkey (Esc gives up).
void BeginHotkeyCapture();
bool HotkeyCapturing();
// What the last capture came to ("Hotkey is now F5.", "H is taken by ...") once, then "" until the next one.
std::string TakeHotkeyMessage();
std::string HotkeyLabel();   // "Player Window Hotkey: M", or "Press a key..." while it waits

// With the row off, a pause this extension made is lifted, so the music does not stay silent with no control
// left to resume it. Boot (registry_boot.cpp) and every toggle (SetAndRecord).
void Sync();

}  // namespace MusicControls
}  // namespace Ext
