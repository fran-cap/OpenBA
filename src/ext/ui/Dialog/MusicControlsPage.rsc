// Dialog/MusicControlsPage.rsc -- ext.music_controls' page in the extension window (NOT RETAIL; authored for this port, src/ext).
//
// docs/extensions/handins/MUSICCONTROLS.md, src/ext/music_controls/toolbar_page.cpp. The game's background music: the
// track played last, what the music channel is doing, Previous / Play-Pause / Next / Random buttons. The
// window around the page is Dialog/ExtensionsWindow.rsc (one tab per active extension page); this file is only the page.
//
// Controller: it looks up, by name: textMusicTrack, textMusicState, buttonMusicPrevious, buttonMusicNext,
// buttonMusicPlayPause, buttonMusicRandom, buttonMusicWindow, buttonMusicKey, textMusicKey, textMusicMessage,
// textMusicTime, progressMusic, and the pictures it puts sprites on:
// imageMusicPrevious, imageMusicPlayPause, imageMusicNext (imageMusicRandom names its sprite here). Texts: Dialog/ExtensionsStringTable.rsc (the Music* keys).

// The page: one column 304 px wide (the track bar's width, which the button rows and the two wide buttons match),
// centered in the page, with the same 8 px between every row. The message line is last: an empty one leaves
// no gap above the buttons.
RibbonDescription pageMusicControls
{
	Alignment _alignment = TopCenter; bool _vertical = true; int _cellPad = 8;
	int _leftPad = 8; int _topPad = 8; int _rightPad = 8; int _bottomPad = 8;
	ElementDescription _elements
	[
		"rowMusicTrack" "rowMusicState" "rowMusicTime" "progressMusic" "rowMusicButtons" "buttonMusicWindow" "buttonMusicKey" "textMusicMessage"
	]
}

// A label and its value; the controller sets the value (the text's parameters, or one of the state strings).
RibbonDescription rowMusicTrack
{
	Alignment _alignment = MidLeft; int _cellPad = 4;
	ElementDescription _elements [ "textMusicTrackLabel" "textMusicTrack" ]
}

// "Time  1:23 / 3:41" and a bar under it; the controller sets the two clocks and the bar.
RibbonDescription rowMusicTime
{
	Alignment _alignment = MidLeft; int _cellPad = 4;
	ElementDescription _elements [ "textMusicTimeLabel" "textMusicTime" ]
}

RibbonDescription rowMusicState
{
	Alignment _alignment = MidLeft; int _cellPad = 4;
	ElementDescription _elements [ "textMusicStateLabel" "textMusicState" ]
}

// The labels are one width so the values line up.
TextDescription textMusicTrackLabel : "Extensions.rsc:textProfile"
{
	int _minWidth = 90; String _text = "MusicTrackLabel";
}

TextDescription textMusicStateLabel : "Extensions.rsc:textProfile"
{
	int _minWidth = 90; String _text = "MusicStateLabel";
}

TextDescription textMusicTimeLabel : "Extensions.rsc:textProfile"
{
	int _minWidth = 90; String _text = "MusicTimeLabel";
}

// "@0 / @1": the time played and the track's length, set by the controller.
TextDescription textMusicTime : "Extensions.rsc:textProfile"
{
	int _minWidth = 150; String _text = "MusicTimeValue";
}

// The track bar: a dark track with a light fill over it, two plain pictures of the dialog sheet's White sprite.
// The controller sets the fill's width (0 .. 304) as the track plays. (The game's own progress bar was tried and
// was not drawn.)
GroupDescription progressMusic
{
	Alignment _alignment = TopLeft;
	ElementDescription _elements [ "imageMusicTrack" "imageMusicFill" ]
}

ImageDescription imageMusicTrack
{
	Alignment _alignment = MidLeft;
	SpriteSheet _spriteSheet = "SpriteSheet.rsc"; String _spriteName = "White"; Color _color = 0xFF151515;
	int _width = 304; int _height = 6;
}

ImageDescription imageMusicFill
{
	Alignment _alignment = MidLeft;
	SpriteSheet _spriteSheet = "SpriteSheet.rsc"; String _spriteName = "White"; Color _color = 0xFFD8D8D8;
	int _width = 1; int _height = 6;
}

// "Track @0 of @1"; the controller fills the two numbers.
TextDescription textMusicTrack : "Extensions.rsc:textProfile"
{
	int _minWidth = 150; String _text = "MusicTrackNumber";
}

// One of the MusicState* strings, chosen by the controller.
TextDescription textMusicState : "Extensions.rsc:textProfile"
{
	int _minWidth = 150; String _text = "MusicStateNone";
}

// The four buttons span the bar's width: 70 px each (a 66 px picture and the button's border) and 8 px between them.
RibbonDescription rowMusicButtons
{
	Alignment _alignment = MidCenter; int _cellPad = 8;
	ElementDescription _elements [ "buttonMusicPrevious" "buttonMusicPlayPause" "buttonMusicNext" "buttonMusicRandom" ]
}

// Previous, Play / Pause and Next are the game's own Speed buttons: the controller copies the sprites of the Speed
// menu's toolbar items (slower, pause, play, faster) onto the first three pictures below. Random's picture is a
// sprite of the game's dialog sheet (the Production tab's icon, 16 px, drawn at the size of the others). The
// buttons are the game's raised buttons (Mod.rsc:buttonMod: a border that lights up and presses), a picture in each.
ImageDescription imageMusicPrevious
{
	SpriteSheet _spriteSheet = "SpriteSheet.rsc"; String _spriteName = "White"; Color _color = 0xFFFFFFFF;
	int _width = 48; int _height = 48; int _leftPad = 9; int _rightPad = 9;
}

ImageDescription imageMusicPlayPause
{
	SpriteSheet _spriteSheet = "SpriteSheet.rsc"; String _spriteName = "White"; Color _color = 0xFFFFFFFF;
	int _width = 48; int _height = 48; int _leftPad = 9; int _rightPad = 9;
}

ImageDescription imageMusicNext
{
	SpriteSheet _spriteSheet = "SpriteSheet.rsc"; String _spriteName = "White"; Color _color = 0xFFFFFFFF;
	int _width = 48; int _height = 48; int _leftPad = 9; int _rightPad = 9;
}

// ProductionTab fills its whole frame, the Speed sprites have a margin of their own: drawn at 32 px (twice its size)
// with 8 px around, so the button is 48 px and the picture fills as much of it as the others.
ImageDescription imageMusicRandom
{
	SpriteSheet _spriteSheet = "SpriteSheet.rsc"; String _spriteName = "ProductionTab"; Color _color = 0xFFFFFFFF;
	int _width = 32; int _height = 32;
	int _leftPad = 17; int _rightPad = 17; int _topPad = 8; int _bottomPad = 8;
}

// Plays the track before the one played last, in the game's own list order (the last one comes before the first).
ButtonDescription buttonMusicPrevious : "Mod.rsc:buttonMod"
{
	ElementDescription _content = "imageMusicPrevious";
	Dialog _toolTipDialog = "ToolTip.rsc"; StringTable _toolTipStringTable = "ExtensionsStringTable.rsc"; String _toolTipText = "MusicPreviousTip";
}

// Pauses the music, or plays it again when it is paused: the picture is the one the Speed menu shows for the other state.
ButtonDescription buttonMusicPlayPause : "Mod.rsc:buttonMod"
{
	ElementDescription _content = "imageMusicPlayPause";
	Dialog _toolTipDialog = "ToolTip.rsc"; StringTable _toolTipStringTable = "ExtensionsStringTable.rsc"; String _toolTipText = "MusicPausedTip";
}

// Plays the track after the one played last, in the game's own list order.
ButtonDescription buttonMusicNext : "Mod.rsc:buttonMod"
{
	ElementDescription _content = "imageMusicNext";
	Dialog _toolTipDialog = "ToolTip.rsc"; StringTable _toolTipStringTable = "ExtensionsStringTable.rsc"; String _toolTipText = "MusicNextTip";
}

// Ends the track so the game chooses the next one itself, by the town's mood and the month.
ButtonDescription buttonMusicRandom : "Mod.rsc:buttonMod"
{
	ElementDescription _content = "imageMusicRandom";
	Dialog _toolTipDialog = "ToolTip.rsc"; StringTable _toolTipStringTable = "ExtensionsStringTable.rsc"; String _toolTipText = "MusicRandomTip";
}

// The player window's two buttons, one under the other, as wide as the bar: open it, and the key that opens or
// closes it. The 300 px label and the button's own border make 304.

ButtonDescription buttonMusicWindow : "Mod.rsc:buttonMod"
{
	StringTable _toolTipStringTable = "ExtensionsStringTable.rsc";
	String _toolTipText = "MusicWindowOpenTip";
	Dialog _toolTipDialog = "ToolTip.rsc";
	ElementDescription _content = "textMusicWindow";
}

TextDescription textMusicWindow : "Mod.rsc:labelMod"
{
	int _minWidth = 300;
	StringTable _stringTable = "ExtensionsStringTable.rsc";
	String _text = "MusicWindowOpen";
}

// The label is set by the controller ("Player Window Hotkey: M", "Press a key..."); a fixed minimum width keeps a
// longer key name from resizing the button.
ButtonDescription buttonMusicKey : "Mod.rsc:buttonMod"
{
	StringTable _toolTipStringTable = "ExtensionsStringTable.rsc";
	String _toolTipText = "MusicKeyTip";
	Dialog _toolTipDialog = "ToolTip.rsc";
	ElementDescription _content = "textMusicKey";
}

TextDescription textMusicKey : "Mod.rsc:labelMod"
{
	StringTable _stringTable = "ExtensionsStringTable.rsc";
	int _minWidth = 300;
	String _text = "MusicParam";
}

// What the last hotkey press came to. One line the controller keeps short.
TextDescription textMusicMessage : "Extensions.rsc:textProfile"
{
	Alignment _alignment = MidLeft;
	int _minWidth = 304;
	String _text = "MusicParam";
}
