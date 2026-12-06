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
