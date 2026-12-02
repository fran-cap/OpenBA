// Dialog/MapPreview.rsc -- the New Game dialog's map preview panel (NOT RETAIL; authored for this port, src/ext;
// docs/extensions/handins/MAPPREVIEW.md). Not a dialog of its own: the elements of one panel that
// src/ext/map_preview/map_preview_dialog.cpp builds and adds to whichever Dialog/NewGame.rsc is in use, vanilla or a mod's,
// beside the dialog's table, on its right (at the end of the ribbon that holds the description box when the table is not
// an item of a layout), so the dialog's table, boxes and buttons stay as that dialog has them. Every name here is NEW;
// the look comes from the game's own NewGame.rsc / SharedElements.rsc objects, taken by reference. Names the controller
// looks up: imageMapPreview, textPreviewCaption. buttonPrevSeed and buttonNextSeed are not in the panel: the controller adds
// them to the dialog's seed row, beside the seed box.

RibbonDescription rowMapPreview
{
	ElementDescription _border = "SharedElements.rsc:sunkenRaisedBorder";

	bool _vertical = true;
	int _cellPad = 4;
	int _leftPad = 8;
	int _rightPad = 8;
	int _topPad = 4;
	int _bottomPad = 8;

	ElementDescription _elements
	[
		"textPreviewTitle"
		"imageMapPreview"
		"textPreviewCaption"
		"textPreviewCaption2"
		"textPreviewCaption3"
		"textPreviewCaption4"
	]
}

StringTable mapPreviewStrings
{
	Entry _strings
	[
		{ String _name = "Title";		String _text = "Map preview";		}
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

// The four lines under the picture: the seed (or a custom map's name), then the water, mountain and flat land shares; the first
// reads "Generating /" while a picture is made and "Preview not available" when there is none. The controller sets each
// line's text from ExtensionsStringTable.rsc (the MapPreview* keys, "@0" for the value). A line wraps inside the picture's width
// so a long one never widens the dialog.
TextDescription textPreviewCaption : "NewGame.rsc:textName"
{
	StringTable _stringTable = "ExtensionsStringTable.rsc";
	String _text = "MapPreviewParam";
	int _minWidth = 0;
	bool _wordWrap = true;
	int _wordWrapSize = 255;
}

TextDescription textPreviewCaption2 : "MapPreview.rsc:textPreviewCaption"
{
}

TextDescription textPreviewCaption3 : "MapPreview.rsc:textPreviewCaption"
{
}

TextDescription textPreviewCaption4 : "MapPreview.rsc:textPreviewCaption"
{
}

ButtonDescription buttonPrevSeed : "SharedElements.rsc:buttonApply"
{
	StringTable _toolTipStringTable = "MapPreview.rsc:mapPreviewStrings";
	String _toolTipText = "PrevSeedTip";
	Dialog _toolTipDialog = "ToolTip.rsc";
	ElementDescription _content = "textPrevSeed";
}

TextDescription textPrevSeed : "SharedElements.rsc:buttonApplyText"
{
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
}

TextDescription textNextSeed : "SharedElements.rsc:buttonApplyText"
{
	int _minWidth = 0;
	int _leftPad = 6;
	int _rightPad = 6;
	StringTable _stringTable = "MapPreview.rsc:mapPreviewStrings";
	String _text = "NextSeed";
}
