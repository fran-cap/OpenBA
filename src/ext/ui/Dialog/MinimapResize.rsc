// Dialog/MinimapResize.rsc -- ext.minimap_resize's grip on the map window (NOT RETAIL; authored for this port, src/ext).
//
// docs/extensions/handins/MINIMAPRESIZE.md, src/ext/minimap_resize/minimap_resize_ui.cpp. One small image, added as the
// last child of the group that holds the map's pictures (Dialog/Map.rsc:content), so it sits in the picture's lower right
// corner. The game's plain white sprite, tinted gray, in a 14 x 14 box; the controller gives it its element id and makes
// it raise events. Dragging it resizes the map; a right press resets the size. Its tool tip is given here, with the
// tool tip dialog, because Element::SetToolTip only turns a tip on for an element that already has that dialog.

ImageDescription imageMinimapGrip
{
	StringTable _toolTipStringTable = "ExtensionsStringTable.rsc";
	String _toolTipText = "MinimapGripTip";
	Dialog _toolTipDialog = "ToolTip.rsc";
	Alignment _alignment = BottomRight;
	int _width = 14;
	int _height = 14;
	SpriteSheet _spriteSheet = "SpriteSheet.rsc";
	String _spriteName = "White";
	Color _color = 0xB0C0C0C0;
}
