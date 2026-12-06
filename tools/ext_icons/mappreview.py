"""tools/ext_icons/mappreview.py -- the white pictogram for the Map preview row (programmer art, our own).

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


def draw_map_preview(px):
    """A framed picture of hills and a sun: the map's picture."""
    _frame(px, 0, 1, 11, 10)
    for i in range(3):
        _dot(px, 2 + i, 8 - i)
        _dot(px, 4 + i, 6 + i)
    for i in range(2):
        _dot(px, 5 + i, 8 - i)
        _dot(px, 7 + i, 7 + i)
    _rect(px, 8, 3, 9, 4)


ICONS = {
    "map_preview": ("A", draw_map_preview),
}
