// Dialog/MapPreview.rsc -- the New Game dialog's map preview panel (NOT RETAIL; authored for this port, src/ext;
// docs/extensions/handins/MAPPREVIEW.md). Not a dialog of its own: the elements of one panel that
// src/ext/map_preview/map_preview_dialog.cpp builds and adds to whichever Dialog/NewGame.rsc is in use, vanilla or a mod's,
// beside the dialog's table, on its right (at the end of the ribbon that holds the description box when the table is not
// an item of a layout), so the dialog's table, boxes and buttons stay as that dialog has them. Every name here is NEW;
// the look comes from the game's own NewGame.rsc / SharedElements.rsc objects, taken by reference. Names the controller
// looks up: imageMapPreview, textPreviewLabel1..4, textPreviewValue1..4. buttonPrevSeed and buttonNextSeed are not in the panel: the controller adds
// them to the dialog's seed row, beside the seed box.

RibbonDescription rowMapPreview
{
	ElementDescription _border = "SharedElements.rsc:sunkenRaisedBorder";

	bool _vertical = true;
	int _cellPad = 2;
	int _leftPad = 8;
	int _rightPad = 8;
	int _topPad = 4;	// the controller sets it, and the title's pads, so the title sits level with the dialog's first row
	int _bottomPad = 6;

	ElementDescription _elements
	[
		"textPreviewTitle"
		"imageMapPreview"
		"tablePreviewCaption"
	]
}

// The caption under the picture: four rows of a label (left-justified) and a value (right-justified in its column, so the
// figures line up under each other). A fifth row of two empty boxes gives each column a set width (the widest label; a
// nine digit seed), so nothing moves when a value changes; the row has no height and so takes no room.
TableDescription tablePreviewCaption
{
	int _width = 2;
	int _height = 5;
	int _spacing = 0;
	TableItem _items
	[
		{ int _x = 0; int _y = 0; ElementDescription _element = "textPreviewLabel1"; }
		{ int _x = 1; int _y = 0; ElementDescription _element = "textPreviewValue1"; }
		{ int _x = 0; int _y = 1; ElementDescription _element = "textPreviewLabel2"; }
		{ int _x = 1; int _y = 1; ElementDescription _element = "textPreviewValue2"; }
		{ int _x = 0; int _y = 2; ElementDescription _element = "textPreviewLabel3"; }
		{ int _x = 1; int _y = 2; ElementDescription _element = "textPreviewValue3"; }
		{ int _x = 0; int _y = 3; ElementDescription _element = "textPreviewLabel4"; }
		{ int _x = 1; int _y = 3; ElementDescription _element = "textPreviewValue4"; }
		{ int _x = 0; int _y = 4; ElementDescription _element = "widthPreviewLabels"; }
		{ int _x = 1; int _y = 4; ElementDescription _element = "widthPreviewValues"; }
	]
}

RibbonDescription widthPreviewLabels
{
	bool _vertical = true;
	int _minWidth = 100;
}

// 100 + 124 is the picture's width: the values end at the picture's right edge.
RibbonDescription widthPreviewValues
{
	bool _vertical = true;
	int _minWidth = 124;
}

StringTable mapPreviewStrings
{
	Entry _strings
	[
		{ String _name = "Title";		String _text = "Map Preview";		}
		{ String _name = "PrevSeed";	String _text = "-";					}
		{ String _name = "NextSeed";	String _text = "+";					}
		{ String _name = "PrevSeedTip";	String _text = "Previous seed: the seed before this one";	}
		{ String _name = "NextSeedTip";	String _text = "Next seed: the seed after this one";		}
	]
}

TextDescription textPreviewTitle : "NewGame.rsc:textName"
{
	StringTable _stringTable = "MapPreview.rsc:mapPreviewStrings";
	String _text = "Title";
}

// The picture: a fixed 224 x 224 box (an image takes its size from _width / _height); the controller replaces the
// sprite with the one it draws. The game's plain white sprite stands in until a preview is made.
ImageDescription imageMapPreview
{
	int _width = 224; int _height = 224;
	SpriteSheet _spriteSheet = "SpriteSheet.rsc"; String _spriteName = "White";
}

// The four rows: the seed (or a custom map's name), then the water, mountain and flat land shares. While a picture is made
// every value is a turning spinner, and a dash when there is none. The controller sets the first label's text from
// ExtensionsStringTable.rsc (Seed, or Map for a picked custom map) and each value's "@0".
TextDescription textPreviewLabel1 : "NewGame.rsc:textName"
{
	Alignment _alignment = MidLeft;
	StringTable _stringTable = "ExtensionsStringTable.rsc";
	String _text = "MapPreviewSeed";
	int _minWidth = 0;
}

TextDescription textPreviewLabel2 : "MapPreview.rsc:textPreviewLabel1"
{
	String _text = "MapPreviewWater";
}

TextDescription textPreviewLabel3 : "MapPreview.rsc:textPreviewLabel1"
{
	String _text = "MapPreviewMountains";
}

TextDescription textPreviewLabel4 : "MapPreview.rsc:textPreviewLabel1"
{
	String _text = "MapPreviewFlat";
}

// A value: no width of its own, so MidRight puts its last character at the right edge of the value column.
TextDescription textPreviewValue1 : "NewGame.rsc:textName"
{
	Alignment _alignment = MidRight;
	StringTable _stringTable = "ExtensionsStringTable.rsc";
	String _text = "MapPreviewParam";
	int _minWidth = 0;
}

TextDescription textPreviewValue2 : "MapPreview.rsc:textPreviewValue1"
{
}

TextDescription textPreviewValue3 : "MapPreview.rsc:textPreviewValue1"
{
}

TextDescription textPreviewValue4 : "MapPreview.rsc:textPreviewValue1"
{
}

ButtonDescription buttonPrevSeed : "SharedElements.rsc:buttonApply"
{
	StringTable _toolTipStringTable = "MapPreview.rsc:mapPreviewStrings";
	String _toolTipText = "PrevSeedTip";
	Dialog _toolTipDialog = "ToolTip.rsc";
	ElementDescription _content = "textPrevSeed";
	int _minWidth = 22;	// both seed buttons one width: "-" is a narrower glyph than "+"
}

TextDescription textPrevSeed : "SharedElements.rsc:buttonApplyText"
{
	Alignment _alignment = MidCenter;
	int _minWidth = 0;
	int _leftPad = 6;
	int _rightPad = 6;
	StringTable _stringTable = "MapPreview.rsc:mapPreviewStrings";
	String _text = "PrevSeed";
}

ButtonDescription buttonNextSeed : "SharedElements.rsc:buttonApply"
{
	StringTable _toolTipStringTable = "MapPreview.rsc:mapPreviewStrings";
	String _toolTipText = "NextSeedTip";
	Dialog _toolTipDialog = "ToolTip.rsc";
	ElementDescription _content = "textNextSeed";
	int _minWidth = 22;
}

TextDescription textNextSeed : "SharedElements.rsc:buttonApplyText"
{
	Alignment _alignment = MidCenter;
	int _minWidth = 0;
	int _leftPad = 6;
	int _rightPad = 6;
	StringTable _stringTable = "MapPreview.rsc:mapPreviewStrings";
	String _text = "NextSeed";
}
