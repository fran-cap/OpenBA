# MINIMAPRESIZE hand-in

`ext.minimap_resize`: the map window (the toolbar's Map utility, `Dialog/Map.rsc`, `MapUI`) gets a small grip in the lower right corner of its picture. Dragging it makes the minimap bigger or smaller (it stays square, as the map is); a right press on the grip goes back to the size that window was made with (192 in the game's `Map.rsc`; a mod's map window has its own, MegaMod's are 128, 370, 550 and 1000). One class A toggle, **off by default**, no serialized state, no lock, live. The size is the per-user setting `ext.minimap_size` in `settings.cfg` (0, or 128 to 1024; 0 means no size of the user's own, so every window keeps the size it was made with), written when a drag ends.

**Status (2026-12-05): built (perf flavour, scan PC), unit-run and looked at in a game on Windows (2026-12-04: the grip is hit, a drag resizes the pictures and the window, a right press resets; 2026-12-05: MegaMod's four map windows, see section 4).** Based on `main` f57da901b. The rules are covered by `tests/unit/ext_minimap_resize_test.cpp`; the window side needs a live map window and is checked by looking at it.

## 1. What it does

- The game draws the minimap as three elements in one group, 192 x 192 in the game's `Map.rsc` and a mod's own size in a mod's map window (MegaMod's `DSMap*.rsc`: 128, 370, 550, 1000) (`Dialog/Map.rsc:content`): `imageMap` (the terrain), `imageOverlay` (the overlay, which takes the clicks) and `frustum` (the camera outline). With the row on, `MapUI::OnCreated` reads the size the window was made with (the terrain picture's height), keeps it, and, when `ext.minimap_size` is not 0, sizes all three to the setting (`ImageElement::SetWidthHeight` for the images; the outline's own `_width` and `_height`, with the size-pending flag set) and adds the grip, a 14 x 14 gray square (`Dialog/MinimapResize.rsc:imageMinimapGrip`), as the last child of the group.
- A left press on the grip starts a drag; each frame the size is the starting size plus the mean of the mouse's horizontal and vertical movement, clamped to 128 to 1024 (or to the window's own size when a mod made it bigger); releasing the button keeps the size. A right press resets to the size this window was made with, not the game's 192. Both write the setting: a reset writes 0, so the next window starts as it was made.
- **Every window starts as it was made** until the user drags one: a map window of MegaMod's 370 starts at 370, not at 192. Once a size is stored it applies to every map window, so MegaMod's variants (which differ only in their starting size) are the same after a drag.
- **Clicks still work.** `MapUI::OnElementEvent` already turns a click into a camera position from the overlay's layout width and height, not from a constant, so a click or drag on a resized map moves the camera to the right place. The camera outline (and the existing `fix.minimap_outline_clip`) read the outline element's own size, which the extension sets.
- The grip has a tool tip (`MinimapGripTip` in `ExtensionsStringTable.rsc`, given to the grip in `MinimapResize.rsc` with the tool tip dialog) that says to drag it and that a right click goes back to the usual size.
- The window grows right and down from its corner; nothing moves it.

## 2. Source

| file | what |
|---|---|
| `src/ext/minimap_resize/minimap_resize.h` | the limits, the clamp, the setting fallback and the drag size (no engine types; unit tested) |
| `src/ext/minimap_resize/minimap_resize_ui.{h,cpp}` | the window side: size the pictures, add the grip, follow the drag, keep the size |
| `src/ext/ui/Dialog/MinimapResize.rsc` | the grip |
| `registry.*` | the row `minimap_resize` and the range key `minimap_size` |
| `tools/ext_icons/minimapresize.py` | the row's icon, generated; no game content is used |

## 3. Seams

| place | change |
|---|---|
| `src/game/Dialog/mapui.cpp`, end of `OnCreated` | `MapOpened` |
| `src/game/Dialog/mapui.cpp`, `OnElementEvent`, first | `MapEvent` (the grip's id is 1001; the overlay's own is 1000) |
| `src/game/Dialog/MapUI.h`, `mapui.cpp` | a new `OnUpdate` override that calls `MapUpdate` each frame. Retail's slot 8 for this class is `DialogController`'s, which does nothing, so the override changes no retail behavior |

With the row off each call returns first on `Ext().minimap_resize`.

## 4. Not done, not known

- **What was looked at (2026-12-04, Windows, perf build):** the grip is added and is hit, a drag resizes the three pictures and the window follows, a right press resets, and the Map data views window works beside it, a stored size is applied at the next game and a right press goes to the made size and stays there, the grip's tool tip shows (2618 unit tests, 0 failures). Graphics backends run: Vulkan and DX11 (the same in both). Not run: Linux, macOS, Android, OpenGL, Metal, the Windows gate and the resave check.
- **Off the screen.** A map window near the right or bottom edge of the screen can grow off it; nothing pulls it back.
- **Texture detail.** The picture is the game's minimap texture stretched; a large size is blurrier, not more detailed. How big the texture is was not checked.
- **Map data views (`ext.map_overlays`)** builds the map window with its views beside the picture and fits the picture to the button column every frame (`FitMap`). While the picture has a size of the user's own (not the size the window was made with), `FitMap` returns first (`MinimapResize::UserSized`), so the two rows work together; at the made size the fit applies as before, from the made size: it takes the side to fit from `MinimapResize::MadeSize`, not the picture's size at the time it is built, which already holds the stored size (a right press on the grip went to the made size and the fit put the stored size back on the next frame). (The first build's grip never loaded: the resource named an alignment `LowerRight`, which the game does not have; it is `BottomRight`.)
- **Not done:** the original's "double click the border to reset", resizing from the border instead of a corner grip, and the mouse wheel zooming the camera over the map.

## 5. Credit

The idea of a resizable minimap is seen in the closed-source Banished UX mod (UI designed by Lucio Arseni). None of that mod's code, strings or art was used.
