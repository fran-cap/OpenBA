// Dialog/FarmingInfoTab.rsc -- ext.farming_info's tab in the Town Hall window (NOT RETAIL; authored for this port, src/ext).
//
// docs/extensions/handins/FARMINGINFO.md, src/ext/farming_info/farming_info_tab.cpp. Every crop, orchard tree and
// livestock the game knows, in three sections: whether the town owns it, how many fields hold it, the squares they
// cover and what stands on them (plants, trees, animals), and a Go button that moves the view to the next field of
// that kind. The window round the tab is the game's Dialog/TownHall.rsc; the controller adds this file's button and
// page to its tab control after the game's own tabs, and hides the game's Trade Items tab (this one replaces it).
// Built on StorageMetricsTab.rsc, which has the working for the page, the box and the scrolling list.
//
// Controller: it looks up tableFarmingInfo in the page and, in each row it clones (ribbonFarmingSectionRow for a section
// header, ribbonFarmingItemRow for a farm type), the elements named below. Texts: Dialog/ExtensionsStringTable.rsc (the
// Farming* keys). The looks are the Town Hall's own, by reference.

// The tab's button: the Town Hall's own Agri tab button and label (its icon), with our own caption.
ButtonDescription buttonFarmingInfoTab : "TownHall.rsc:buttonAgri"
{
	ElementDescription _content = "labelFarmingInfoTab";
}

LabelDescription labelFarmingInfoTab : "TownHall.rsc:labelAgri"
{
	StringTable _stringTable = "ExtensionsStringTable.rsc";
	String _text = "FarmingTab";
}

RibbonDescription pageFarmingInfo
{
	Alignment _alignment = TopLeft; bool _vertical = true;
	ElementDescription _elements [ "groupFarmingTitle" "groupFarmingInfo" ]
}

TextDescription textFarmingInfoTitle : "TownHall.rsc:inventoryTitle"
{
	StringTable _stringTable = "ExtensionsStringTable.rsc";
	String _text = "FarmingTitle";
}

// The title and, on its line at the right, the check box (the Town Hall's own Inventory tab sets its title and combos the
// same way): every type the game knows <-> only the types the town has (or uses).
GroupDescription groupFarmingTitle
{
	Flags _flags = ExpandWidth;
	ElementDescription _elements [ "textFarmingInfoTitle" "ribbonFarmingFilter" ]
}

RibbonDescription ribbonFarmingFilter
{
	Alignment _alignment = MidRight;
	int _cellPad = 4; int _rightPad = 12;
	ElementDescription _elements [ "checkFarmingOnlyOwned" "textFarmingOnlyOwned" ]
}

CheckDescription checkFarmingOnlyOwned : "Extensions.rsc:checkLoaded"
{
	Dialog _toolTipDialog = "ToolTip.rsc";
	StringTable _toolTipStringTable = "ExtensionsStringTable.rsc";
	String _toolTipText = "FarmingTipOnlyOwned";
}

TextDescription textFarmingOnlyOwned : "Extensions.rsc:textProfile"
{
	Alignment _alignment = MidLeft;
	StringTable _stringTable = "ExtensionsStringTable.rsc";
	String _text = "FarmingOnlyOwned";
}

GroupDescription groupFarmingInfo
{
	Flags _flags = ExpandWidth;
	int _leftPad = 4; int _rightPad = 4; int _bottomPad = 4;
	ElementDescription _elements [ "TownHall.rsc:containerBorder" "ribbonFarmingInfoBox" ]
}

RibbonDescription ribbonFarmingInfoBox
{
	Alignment _alignment = TopLeft; bool _vertical = true;
	ElementDescription _elements [ "ribbonFarmingInfoHeader" "containerFarmingInfo" ]
}

// The column headers, as wide as the rows' cells below them.
RibbonDescription ribbonFarmingInfoHeader
{
	Alignment _alignment = TopLeft; int _cellPad = 2; int _topPad = 8; int _leftPad = 8;
	ElementDescription _elements
	[
		"textFarmingHeaderName" "textFarmingHeaderOwned" "textFarmingHeaderInUse" "textFarmingHeaderTiles" "textFarmingHeaderItems"
	]
}

TextDescription textFarmingHeaderName : "TownHall.rsc:storageHeader"
{
	StringTable _stringTable = "ExtensionsStringTable.rsc";
	String _text = "FarmingHeaderName"; int _minWidth = 170;
}

TextDescription textFarmingHeaderOwned : "TownHall.rsc:storageHeader"
{
	StringTable _stringTable = "ExtensionsStringTable.rsc";
	String _text = "FarmingHeaderOwned"; int _minWidth = 56;
	Dialog _toolTipDialog = "ToolTip.rsc";
	StringTable _toolTipStringTable = "ExtensionsStringTable.rsc";
	String _toolTipText = "FarmingTipOwned";
}

TextDescription textFarmingHeaderInUse : "TownHall.rsc:storageHeader"
{
	StringTable _stringTable = "ExtensionsStringTable.rsc";
	String _text = "FarmingHeaderInUse"; int _minWidth = 40;
	Dialog _toolTipDialog = "ToolTip.rsc";
	StringTable _toolTipStringTable = "ExtensionsStringTable.rsc";
	String _toolTipText = "FarmingTipInUse";
}

TextDescription textFarmingHeaderTiles : "TownHall.rsc:storageHeader"
{
	StringTable _stringTable = "ExtensionsStringTable.rsc";
	String _text = "FarmingHeaderTiles"; int _minWidth = 46;
	Dialog _toolTipDialog = "ToolTip.rsc";
	StringTable _toolTipStringTable = "ExtensionsStringTable.rsc";
	String _toolTipText = "FarmingTipTiles";
}

TextDescription textFarmingHeaderItems : "TownHall.rsc:storageHeader"
{
	StringTable _stringTable = "ExtensionsStringTable.rsc";
	String _text = "FarmingHeaderItems"; int _minWidth = 46;
	Dialog _toolTipDialog = "ToolTip.rsc";
	StringTable _toolTipStringTable = "ExtensionsStringTable.rsc";
	String _toolTipText = "FarmingTipCount";
}

ContainerDescription containerFarmingInfo
{
	int _topPad = 2;
	int _leftPad = 8;
	int _bottomPad = 8;
	int _rightPad = 8;

	int _width = -1;
	int _height = 262;
	int _scrollSpacing = 4;

	bool _allowShrinkHeight = true;

	ElementDescription _verticalScroll = "SharedElements.rsc:verticalScrollbar";
	ElementDescription _content = "tableFarmingInfo";
}

TableDescription tableFarmingInfo
{
	int _width = 1;
	int _height = 1;
	int _spacing = 2;
	TableItem _items [ { int _x = -1; int _y = -1; ElementDescription _element = "ribbonFarmingItemRow"; } ]
}

// A section header: the fold button and the section's name (together the name column's 170), then, under the Owned
// column, how many of the section's types the town owns ("1 / 64"; its tip says what the two numbers are). The code
// sets the name's width: the column less the fold button's.
RibbonDescription ribbonFarmingSectionRow
{
	int _cellPad = 2;
	ElementDescription _elements [ "buttonFarmingFold" "textFarmingSectionName" "textFarmingSectionOwned" ]
}

// The fold button of a section header: "-" while the section lists its types, "+" while it is folded.
ButtonDescription buttonFarmingFold : "SharedElements.rsc:buttonApply"
{
	ElementDescription _content = "textFarmingFold";
	Dialog _toolTipDialog = "ToolTip.rsc";
	StringTable _toolTipStringTable = "ExtensionsStringTable.rsc";
	String _toolTipText = "FarmingTipFold";
}

TextDescription textFarmingFold : "SharedElements.rsc:buttonApplyText"
{
	StringTable _stringTable = "ExtensionsStringTable.rsc";
	String _text = "FarmingParam";
	int _minWidth = 10;
}

TextDescription textFarmingSectionName : "TownHall.rsc:storageHeader"
{
	StringTable _stringTable = "ExtensionsStringTable.rsc";
	String _text = "FarmingParam"; int _minWidth = 170;
}

TextDescription textFarmingSectionOwned : "TownHall.rsc:storageHeader"
{
	StringTable _stringTable = "ExtensionsStringTable.rsc";
	String _text = "FarmingOwnedCount"; int _minWidth = 56;
	Dialog _toolTipDialog = "ToolTip.rsc";
	StringTable _toolTipStringTable = "ExtensionsStringTable.rsc";
	String _toolTipText = "FarmingTipOwnedCount";
}

// A farm type: its icon and name (set by the controller from the type's own SelectDescription, as the Town Hall's Agriculture tab
// sets its labels), whether the town owns it, how many fields hold it, the tiles (animals for a pasture), and the Go button.
RibbonDescription ribbonFarmingItemRow
{
	int _cellPad = 2;
	ElementDescription _elements
	[
		"labelFarmingName" "textFarmingOwned" "textFarmingInUse" "textFarmingTiles" "textFarmingItems" "buttonFarmingGo"
	]
}

LabelDescription labelFarmingName
{
	ElementDescription _border = "SharedElements.rsc:flatButtonEnabledBorder";
	Alignment _alignment = MidLeft;
	Font _font = "Font/FontSmall.rsc";
	StringTable _stringTable = "Dialog/StringTable.rsc:rawMaterial";
	SpriteSheet _spriteSheet = "Dialog/SpriteSheet.rsc";
	String _spriteName = "CropFieldSelect";
	int _minWidth = 170; int _leftPad = 2; int _topPad = 2; int _bottomPad = 2;
	int _spacing = 6;
	LabelPosition _labelPosition = TextRight;
	Alignment _textAlignment = MidLeft;
}

TextDescription textFarmingOwned
{
	ElementDescription _border = "SharedElements.rsc:flatButtonEnabledBorder";
	StringTable _stringTable = "ExtensionsStringTable.rsc";
	Alignment _alignment = MidLeft;
	Font _font = "Font/FontSmall.rsc";
	String _text = "FarmingParam"; int _minWidth = 56;
	int _leftPad = 2; int _topPad = 2; int _bottomPad = 2;
}

TextDescription textFarmingInUse : "textFarmingOwned"
{
	int _minWidth = 40;
}

TextDescription textFarmingTiles : "textFarmingOwned"
{
	int _minWidth = 46;
}

TextDescription textFarmingItems : "textFarmingOwned"
{
	int _minWidth = 46;
}

// The Go button: the game's small apply button with an arrow of the game's own sheet (ArrowRight) and a tip.
ButtonDescription buttonFarmingGo : "SharedElements.rsc:buttonApply"
{
	ElementDescription _content = "imageFarmingGo";
	Dialog _toolTipDialog = "ToolTip.rsc";
	StringTable _toolTipStringTable = "ExtensionsStringTable.rsc";
	String _toolTipText = "FarmingGoTip";
}

ImageDescription imageFarmingGo
{
	SpriteSheet _spriteSheet = "Dialog/SpriteSheet.rsc";
	String _spriteName = "ArrowRight";
}
