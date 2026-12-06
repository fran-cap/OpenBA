"""tools/ext_icons/farminginfo.py -- the white pictogram for the Farming info row (programmer art, our own).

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


def draw_farming_info(px):
    """A sprout: the field's numbers."""
    _rect(px, 5, 4, 6, 10)
    _rect(px, 2, 4, 4, 5)
    _rect(px, 7, 2, 9, 3)
    _rect(px, 1, 11, 10, 11)


ICONS = {
    "farming_info": ("A", draw_farming_info),
}
