# MUSICCONTROLS hand-in (Music controls)

`ext.music_controls`: controls for the game's own background music on a Music page of the extension window. One class A
row, **off by default**, live, no state of its own (nothing is saved in the town, no sim effect).

## 1. What it does

With the row on, the toolbar's extension button (the Reports group, `src/ext/toolbar/`) opens the extension window, and its
Music tab shows:

| Control | What it does |
| --- | --- |
| Now playing | "Track 7 of 15": the track the game played last, by its place in the game's track list (`Game/MusicTracks.rsc`). The tracks have no names in the game's data, so they are numbered. "Track - of 15" before the first one has played |
| Time | "1:23 / 3:41": how long the track has played and how long it is, with a progress bar under it. The length shows "-:--" when the track's data does not give one |
| Status | Playing, Paused, Between tracks (a track ended and the game has not started the next one), or No music in this game |
| Previous / Next | (the Speed menu's slower and faster pictures) play the track before or after the one played last, in the list's order, wrapping at both ends. The one playing is stopped first. With no track played yet, Next plays the first and Previous the last |
| Random | (the Production tab's picture from the game's dialog sprites) ends the track that is playing, so the game picks the next one itself, by the town's mood and the month, as it always does |
| Play / Pause | (the Speed menu's pause and play pictures) pauses and resumes the music channel; the picture shows what the next press does |

A track picked with Previous or Next ignores the track's mood and month window: it is the player's choice. When it ends the
game's own pick takes over again, and does not repeat that track straight away (the same rule as for its own picks).
Picking a track while the music is paused resumes it.

The clock is the game's own: `Audio::Scene::Update` adds the frame time to the music channel's `startTime` every frame the
channel is not paused, and a resumed effect starts again at that offset, so `Scene::Channel::startTime` of the music effect
is the position in the track (a pause holds it, a new track starts it at 0). The length is the last entry of the track's xWMA
seek table (the decoded bytes of the whole track, `SoundBuffer::GetWMAData`) over rate x channels x 2 bytes a second
(`music_rules.h` `LengthSeconds`).

The time bar answers a press of the left mouse button on it (read from the key map each frame the view shows; the bar as a button hid its picture), but only when this view's own dialog is the one under the mouse (`GetFirstContainedDialog`), so a window lying over the bar does not seek: it restarts the current track at the clicked share of the bar (`Seek`: `Scene::PlayEffect` with the offset as its start time, the way a resumed track starts; the seek is as fine as one xWMA packet). Seeking also resumes a paused channel.

The four buttons are the game's raised buttons (`Mod.rsc:buttonMod`: a border that lights on hover and presses) with a picture
in each.

### The player window

The Music tab's "Open Player Window" button opens a small window of its own (`Dialog/MusicWindow.rsc`, `player_window.cpp`,
the favorites window's way: the game's title bar, not modal, no pause, dragged by the title bar, it stays where it was left
during the session) with the same controls as the tab: the track, the status, the time and bar and the four buttons. Its rows
are the page's own descriptions (`MusicControlsPage.rsc:rowMusicTrack` and so on), and one `View` (`music_view.cpp`) is bound
to the window or to the page, so the two cannot differ. The window shows the music every frame it is open, so it works with the
extension window closed. Turning the row off closes it.

A hotkey (M until changed) opens or closes the window on the map. It is read once per frame, `Ext::MusicControls::BeginFrame`,
called from `GameUpdateLoop::Update` beside `BuildingFinder::BeginFrame` (the extension's one engine seam, a single gated call),
from the keyboard state the game itself polls (`Input::KeyTables::kIndexToVirtualKey`). It does nothing while a text box has the
focus (`KeyMap::_suspendCount`) or while a dialog that pauses the game is open; a key held through the menu's closing does not
toggle the window afterwards. The tab's "Player Window Hotkey" button changes the key: the next letter, digit or F1-F12 pressed
becomes the hotkey (Esc gives up). A key the game binds is refused with the binding's name, and so is the Find Buildings window's
key; if the two are the same key anyway (set before this extension existed), Find Buildings keeps it and this one does nothing.
The choice is `ext.music_controls_hotkey` in settings.cfg (the Win32 virtual key code).

Previous, Play / Pause and Next have no pictures of their own: when the page opens it looks up the toolbar items of the Speed menu
in `Dialog/Toolbar.rsc` (actions slower, pause, play, faster) and puts their sprites on the three buttons. If an item is not
found the button stays blank but works (its tip says what it does). Random's picture is not looked up: the page's layout
names the sprite `ProductionTab` of the dialog sprite sheet.
The Play / Pause picture follows the channel's own pause flag every frame, so it also shows the pause the game's main menu puts on the
music while it is open (the menu pauses sound type 2, the music channel, and lifts it on closing). That lift also ends a
pause the player made with this page: the music plays again after the menu closes.

## 2. Where it hooks

No retail function is changed. The one seam is the hotkey's per-frame call, `Ext::MusicControls::BeginFrame` in `GameUpdateLoop::Update` (a single gated call, section 1). The page and the window work through the objects the game already has:

- **The music player** (`GameUpdateLoop::m_musicPlayer`, `src/game/Game/MusicPlayer.h`, retail `Update` 0x1400a40e0). It
  returns while `Audio::Scene::IsEffectPlaying(effect)`, so ending the effect makes it pick a track on the next frame, and a
  track played from here by setting `effect` and `lastTrack` is looked after by the same code. The page reads the track list
  (`MusicList::_entries`) and finds the track played last by comparing `lastTrack` with each entry's sound.
- **The audio scene** (`GameUpdateLoop::m_audioScene`): `PlayEffect` with sound type 2 and a zero start time (the call the
  game's own pick makes), `StopEffect`, `Pause(2, ...)` and `IsPaused(2)`.
- **Nothing outside a game.** The music player exists only in a game (the main menu has its own scene), so the page reads
  "No music in this game" when there is none, and the buttons do nothing.

Files: `src/ext/music_controls/music_rules.h` (standard C++: the state the page shows and the Previous / Next step, unit
tested), `music_controls.h/.cpp` (the calls into the music player and audio scene), `toolbar_page.cpp` and
`src/ext/ui/Dialog/MusicControlsPage.rsc` (our own text `.rsc`; strings `Music*` in `ExtensionsStringTable.rsc`; the page
re-reads the game's music each frame it shows, via the host's `tick`, and sets a text only when it changed),
`tools/ext_icons/musiccontrols.py` (the row's icon).

Registration: `registry.cpp/.h` (the row), `registry_boot.cpp` (`Sync`, below), `toolbar.h/.cpp` (the page; the window now has
9 pages, so `kMaxPages` is 9), `resources.cpp` and `CMakeLists.txt` (the embedded `.rsc`), `ExtensionsSprites.rsc` and the
baked sprite data.

`Sync` (boot, and every toggle through `SetAndRecord`): with the row off, a pause this page made is lifted, so the music is
not left silent with no control to resume it. A pause is only lifted if this page made it (a flag that clears as soon as the
channel is seen running).

Why a page and not a button of its own: the toolbar gets ONE extension button and every in-game control is a page of its
window (`docs/extensions/DESIGN.md`, Surfaces, ruled 2026-10-20). Why off by default although class A: turning it on adds a
tab to the extension window (the same call as `fps_counter` and `building_finder`).

## 3. Tests

`tests/unit/ext_music_controls_test.cpp`: no tracks is "no music" whatever else is true; the state follows the channel
(playing, between tracks, and paused first, since a paused channel keeps its effect); Previous and Next wrap at both ends;
from no track or a track outside the list forward is the first and backward the last; one- and two-track lists and an empty
one; a step longer than the list. `ext_rsc_text_parse_music_controls_page`, the toolbar page list (9 pages), the registry's
default-off rule, the string-table count and the row icon are covered by the existing suites, updated for the new row.

## 4. Not done, and not looked at

- **What was run:** built (Windows, MinGW, perf flavour) and unit-run (`ninja unit` and `ninja OpenBA`, 0 failures). The page
  and the player window were looked at in a game on Windows, with every button, the bar's seek and the hotkey. Not run: the
  Windows gate and the resave check (the maintainer's), Vulkan, Metal, Linux, Android and macOS.
- **The risk in a running game:** stopping a streamed music effect and starting another. The game has had a crash around a
  streamed music effect being unloaded (the "No crash when streamed music is unloaded" extension and `StopMusic`'s comment),
  and retail itself never stops a track before it ends. Next, Previous and Random do exactly that. They were used in a game
  session without trouble; it was not stress tested.
- Track names: the tracks have none in the game's data, so they are numbered. A track's mood and month window are not shown.
- No history ("Previous" is the previous track of the list, not the one heard before), no repeat, no playlist and no volume
  control (the game's own music volume setting is unchanged).
- Playing the player's own audio files is not done. It needs an audio decoder and a thread of its own and is a separate,
  larger change: the game's stream is tied to its xWMA format.
- Not looked at: the Play / Pause button while the game's own pause menu is open; a mod whose `MusicTracks.rsc` holds a different
  number of tracks; Vulkan, Metal, Linux, Android or macOS; the Windows gate and the resave check (the maintainer's).
