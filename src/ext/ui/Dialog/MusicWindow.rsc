// Dialog/MusicWindow.rsc -- ext.music_controls' player window (NOT RETAIL; authored for this port, src/ext).
//
// docs/extensions/handins/MUSICCONTROLS.md. A small utility-style window like Dialog/FavoritesWindow.rsc (the game's
// own title bar, no flags: not modal, it does not pause the game): the same controls as the Music page, so the
// music can be steered with the extension window closed. The rows are the page's own (Dialog/MusicControlsPage.rsc:
// the track, the status, the time, the bar and the four buttons), so the window and the page cannot differ.
//
// Controller: src/ext/music_controls/player_window.cpp. It looks up, by name: labelTitle, buttonClose and
// borderTitle (the title bar's); the music controls by the names music_view.cpp looks up.

Dialog resource
{
	ElementDescription _rootElement = "dialogRoot";
}

GroupDescription dialogRoot
{
	Alignment _alignment = TopLeft;
	ElementDescription _elements [ "SharedElements.rsc:dialogBorder" "dialogBody" ]
}

RibbonDescription dialogBody
{
	bool _vertical = true; int _cellPad = 4;
	int _leftPad = 8; int _rightPad = 8; int _topPad = 8; int _bottomPad = 8;
	ElementDescription _elements
	[
		"StandardDialog.rsc:titleBar" "MusicControlsPage.rsc:rowMusicTrack" "MusicControlsPage.rsc:rowMusicState"
		"MusicControlsPage.rsc:rowMusicTime" "MusicControlsPage.rsc:progressMusic" "windowMusicButtons"
	]
}

// The page's button row. It is as wide as the time bar, which is the widest line of the window, so it fills
// the window's width; the alignment keeps it centered if a line is ever wider.
RibbonDescription windowMusicButtons : "MusicControlsPage.rsc:rowMusicButtons"
{
	Alignment _alignment = MidCenter;
}
