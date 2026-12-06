// Dialog/LoadTowns.rsc -- the Load screen's town list (NOT RETAIL; authored for this port, src/ext;
// docs/extensions/handins/LOADTOWNS.md). Not a dialog of its own: pageSelectTowns is built by
// src/ext/load_towns/load_towns_dialog.cpp and added as one more page of the Load screen's mainPage, in place of the game's
// page of saves: a column of towns on the left (one button per town, with its number of saves) and, to its right, the same
// scrolling table of save thumbnails the game's page has (tableLoadSaves, which the dialog's code fills as it fills
// tableSaveList). Every name here is NEW; the look comes from the game's own SaveLoad.rsc / SharedElements.rsc objects,
// taken by reference. Names the controller looks up: tableLoadTowns, tableLoadSaves, textTownMarker, textTownName, textTownCount.

RibbonDescription pageSelectTowns
{
	bool _vertical = false;
	int _cellPad = 8;

	ElementDescription _elements
	[
		"groupTowns"
		"groupSaves"
	]
}

// The town column: a scrolling table of one column, 180 wide with its scroll bar.
ContainerDescription groupTowns
{
	int _leftPad = 8;
	int _topPad = 8;
	int _rightPad = 4;
	int _bottomPad = 8;

	int _width = 180;
	int _height = 344;
	int _scrollSpacing = 4;

	ElementDescription _verticalScroll = "SharedElements.rsc:verticalScrollbar";
	ElementDescription _content = "tableLoadTowns";
}

TableDescription tableLoadTowns
{
	int _width = 1;
	int _height = 1;
}

// The saves of the chosen town: the game's own container, with its own table name.
ContainerDescription groupSaves
{
	int _leftPad = 8;
	int _topPad = 8;
	int _rightPad = 8;
	int _bottomPad = 8;

	int _width = 556;
	int _height = 344;
	int _scrollSpacing = 4;

	ElementDescription _verticalScroll = "SharedElements.rsc:verticalScrollbar";
	ElementDescription _content = "tableLoadSaves";
}

TableDescription tableLoadSaves
{
	int _width = 1;
	int _height = 1;
}

// One town: the Apply button (the game's packages hold only reached objects, and SharedElements.rsc:borderButton is not
// among them: the first version named it and the page was never built) holding the name and, after it, the number of
// saves. Built once per town.
// The width is the list's viewport (Ext::ListWidth), set by the dialog's code as the button is built.
ButtonDescription buttonLoadTown : "SharedElements.rsc:buttonApply"
{
	ElementDescription _content = "rowLoadTown";
	int _minHeight = 24;
}

RibbonDescription rowLoadTown
{
	bool _vertical = false;
	int _cellPad = 6;
	Flags _flags = ExpandWidth;
	ElementDescription _elements
	[
		"textTownMarker"
		"textTownName"
		"textTownCount"
	]
}

// The mark of the chosen town: shown on its button, transparent on the others (the code sets the color).
// No _minWidth: its box is the glyph, and the left pad puts the glyph midway between the button's edge and
// the name (the row's _cellPad is the space on its right).
TextDescription textTownMarker
{
	Alignment _alignment = MidLeft;
	Font _font = "Font\FontSmall.rsc";
	StringTable _stringTable = "ExtensionsStringTable.rsc";
	String _text = "LoadTownsMarker";
	int _leftPad = 10;
}

TextDescription textTownName
{
	Alignment _alignment = MidLeft;
	Font _font = "Font\FontSmall.rsc";
	StringTable _stringTable = "StringTable.rsc:general";
	String _text = "Parameter";
	int _minWidth = 110;
	bool _wordWrap = true;
	int _wordWrapSize = 110;
}

// The number of saves, right-justified: the row's last cell runs to the row's right edge (the row is
// ExpandWidth), and this box is only as wide as its digits (no _minWidth, no ExpandWidth), so MidRight puts
// every count's last digit on the same line.
TextDescription textTownCount
{
	Alignment _alignment = MidRight;
	Font _font = "Font\FontSmall.rsc";
	StringTable _stringTable = "StringTable.rsc:general";
	String _text = "Parameter";
	int _rightPad = 10;
}
