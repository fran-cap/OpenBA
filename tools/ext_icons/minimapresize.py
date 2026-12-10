"""tools/ext_icons/minimapresize.py -- the white pictogram for the Resizable map row (programmer art, our own).

Same conventions as buildingfinder.py: draw(px) paints the 12 x 12 interior (x, y in [2, 13]) of a 16 x 16 tile, white
over the tier colour. Each icon is a few filled rectangles on a 12 x 12 grid (0, 0 top left).
"""

WHITE = (255, 255, 255, 255)


def _dot(px, x, y):
    if 0 <= x < 12 and 0 <= y < 12:
        px[2 + x, 2 + y] = WHITE


def _rect(px, x0, y0, x1, y1):
    for y in range(y0, y1 + 1):
        for x in range(x0, x1 + 1):
            _dot(px, x, y)


def _frame(px, x0, y0, x1, y1):
    _rect(px, x0, y0, x1, y0)
    _rect(px, x0, y1, x1, y1)
    _rect(px, x0, y0, x0, y1)
    _rect(px, x1, y0, x1, y1)


def draw_minimap_resize(px):
    """A frame with a diagonal arrow to its corner: the minimap made bigger."""
    _frame(px, 0, 0, 11, 11)
    for i in range(6):
        _dot(px, 3 + i, 8 - i)
    _rect(px, 5, 3, 8, 3)
    _rect(px, 8, 3, 8, 6)


ICONS = {
    "minimap_resize": ("A", draw_minimap_resize),
}


def minimap_grip_glyph():
    """A 16 x 16 white right triangle in the lower right corner (its right angle in the corner, its slope toward
    the upper left): the grip on the map window's lower right corner. The game tints it gray (MinimapResize.rsc)."""
    from PIL import Image
    img = Image.new("RGBA", (16, 16), (255, 255, 255, 0))
    px = img.load()
    for y in range(1, 15):          # row y has (y) cells, right-aligned to x = 14: a staircase of 14 rows
        for x in range(15 - y, 15):
            px[x, y] = WHITE
    return img


# not a registry row icon: the grip's triangle (tools/ext_sprites.py draws it as Glyph_minimap_grip.png)
GLYPHS = {
    "minimap_grip": minimap_grip_glyph,
}
