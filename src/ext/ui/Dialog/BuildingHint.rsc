// Dialog/BuildingHint.rsc -- ext.building_hints' line in the hint of a building (NOT RETAIL; authored for this port,
// src/ext).
//
// docs/extensions/handins/BUILDINGHINTS.md. A column in the place of the hint's description (Dialog/ToolTipToolBar.rsc:
// textToolTip): the description, then one or more rows of parts. A part is an icon and its words. The work to build it
// is a part too, behind the costs.
//
// Controller: src/ext/building_hints/building_hints.cpp. It looks up, by name: imageBuildingHint, textBuildingHint.

RibbonDescription ribbonBuildingHint
{
	Alignment _alignment = TopLeft;
	bool _vertical = true;
	int _bottomPad = 3;
}

// kPartGap in the controller is this _cellPad.
RibbonDescription ribbonBuildingHintRow
{
	Alignment _alignment = TopLeft;
	int _topPad = 1;
	int _cellPad = 8;
}

RibbonDescription ribbonBuildingHintPart
{
	Alignment _alignment = TopLeft;
	int _cellPad = 4;
	ElementDescription _elements [ "imageBuildingHint" "textBuildingHint" ]
}

ImageDescription imageBuildingHint
{
	Alignment _alignment = MidLeft;
	SpriteSheet _spriteSheet = "SpriteSheet.rsc";
	String _spriteName = "StorageTab";
	int _width = 13;
	int _height = 13;
	int _leftPad = 2; int _rightPad = 1; int _topPad = 2; int _bottomPad = 1;
}

TextDescription textBuildingHint
{
	Alignment _alignment = MidLeft;
	Font _font = "Font\FontSmall.rsc";
	StringTable _stringTable = "ExtensionsStringTable.rsc";
	String _text = "FinderParam";
}
