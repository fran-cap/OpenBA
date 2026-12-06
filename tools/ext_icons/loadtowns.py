"""tools/ext_icons/loadtowns.py -- the white pictogram for the Load screen towns row (programmer art, our own).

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


def draw_load_towns(px):
    """Three rows, each with a marker: the towns in the saves."""
    for y in (1, 5, 9):
        _rect(px, 1, y, 2, y + 1)
        _rect(px, 4, y, 10, y + 1)


ICONS = {
    "load_towns": ("A", draw_load_towns),
}
