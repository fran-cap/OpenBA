# REMOVETOOL hand-in

`ext.remove_tool`, class A, off by default: one key for everything the removal tools do. X takes a removal tool in the hand that removes what the drag starts on, and only that kind.

## 1. What it does
* **A building, a site, a field or a bridge** under the mouse: structures only. **A road** (built or ordered): roads only. **Anything else**, bare ground too: trees, stone and iron. The gaps between trees are most of a forest, and it is the one kind that never takes away what the player has built.
* The kind is chosen anew while no drag runs, and kept from the first press to the end of the drag, also between the two clicks of a click and a click.
* It is the game's own removal tool for that kind (`RemovalTool`, selected with the toolbar's template), so the tiles, the label beside the mouse, the sounds and the orders are the game's, and so is a mod's change to them. A single building needs a second click, as with the tool from the toolbar.
* A tool picked from the toolbar or on the Find Buildings page is the player's own from then on, also when it is the one that is in the hand: it no longer follows the mouse. While the mouse is over a dialog nothing changes either.
* A right click puts it away as any tool. The game's Cancel key (Esc until the player changes it) does too, instead of opening the pause menu.

The templates are looked up in the toolbar when the key is pressed (`PickOffer`): the tool that takes that kind and nothing else, for resources the one for every resource. A kind the toolbar has no tool for keeps the tool that is in the hand.

## 2. The key
On the Options dialog's Enhanced tab ("Removal key", `ext.remove_tool_key`, 88 = X). A click opens the game's own "press a key" window. It takes a letter, a digit or F1 to F12 that the game does not use, or a saved camera view's key. It cannot be set to none there (the window's Unbind click is read as a mouse button and ignored); 0 in `settings.cfg` does that, and so does turning the extension off. The keys of the Find Buildings and the Music page are refused while those are on, and those two pages refuse this one. A key the game got on its Input tab later is the game's: the extension does not answer to it. The row shows while the extension is on.

**The key is the only way to the tool.** On a phone or a tablet without a keyboard the row does nothing; the toolbar's own removal tools are there as before.

X is the key of the second saved camera view. The view does not jump while the extension has the key, which is why the row is off by default.

`ReadHotkeys` runs in `PlayerToolManager::UpdateHotkeys` before the current tool reads its keys, and only while the game's keys are not suspended, so it is quiet in a text box, and with Ctrl or Alt held.

## 3. Files and seams
| place | role |
|---|---|
| `src/ext/remove_tool/kinds.h` | what a tile is, and which of the toolbar's tools takes it (pure, `tests/unit/ext_remove_tool_test.cpp`) |
| `src/ext/remove_tool/remove_tool.h/.cpp` | the key, the tile under the mouse, the tool in the hand |
| `src/ext/remove_tool/enhanced_entry.cpp` | the "Removal key" row |
| `src/ext/enhanced_tab/key_row.h/.cpp`, `src/ext/ui/own_key.h/.cpp` | such a row and such a key, for any extension (`tests/unit/ext_own_key_test.cpp`); the texts are the `OwnKey*` ones of `ExtensionsStringTable.rsc` |
| `src/ext/ui/key_state.h`, `key_character.h` | the keyboard by virtual key and by the player's letters (`tests/unit/ext_key_character_test.cpp`) |
| `Platform::Input::LayoutCharacter` (`input_sdl.cpp`) | the letter on a key in the player's layout, so the row shows Y for the Hungarian Y key |
| `tools/ext_icons/removetool.py` | the row's icon |

Seams: `camera_input.cpp` (`UpdateHotkeys`: the key, the camera views), `toolbardialog.cpp` (`SelectTool`: a tool the player picks; Cancel). Class A: what it removes is ordered by the game's own tool, as if the player had taken it from the toolbar. Row off: `ReadHotkeys` still runs once a frame, and puts the tool away if the row was turned off with it in the hand; no key of the extension is read and no camera view is held back. No game content is in the tree.

## 4. Looked at
In a game (Linux release build, Vulkan, 1920 x 1080, scripted input, screenshots), in a town: drags from a tree over fields and roads, from a road over a market and a field, from a house over fields and trees; one building with two clicks; Esc and a right click in the middle; the key changed, and a game key refused. After the key: a removal tool picked in the toolbar and one picked on the Find Buildings page, each then held over a house. Cancel moved to another key; a removal key the game has too; a number in `settings.cfg` that is no key; this key refused on the Find Buildings and the Music page.

**Not looked at:** a bridge, a tunnel, a pasture; Windows, macOS, Android and touch controls; DirectX 11 and Metal; the Windows gate and the resave check (the maintainer's).

**Seen on the way, not changed here:** in the game's "press a key" window a click on Unbind (or on Cancel) is taken as the key "Mouse 1", on the Input tab too. So the row cannot be set to none with the mouse; `ext.remove_tool_key=0` in `settings.cfg` does it.
