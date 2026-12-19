"""tools/ext_icons/calendarnames.py -- the white pictogram for the Calendar names row (programmer art, our own).

Same conventions as minimapresize.py: draw(px) paints the 12 x 12 interior (x, y in [2, 13]) of a 16 x 16 tile, white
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


def draw_calendar_names(px):
    """A calendar page: a frame with a filled header, two binding rings above it and a grid of days below."""
    _rect(px, 0, 2, 11, 3)        # the header
    _rect(px, 0, 4, 0, 11)        # the page's sides and bottom
    _rect(px, 11, 4, 11, 11)
    _rect(px, 0, 11, 11, 11)
    _rect(px, 3, 0, 3, 2)         # the two rings
    _rect(px, 8, 0, 8, 2)
    for y in (6, 9):              # the days: two rows of three dots
        for x in (3, 5, 7, 9):
            _dot(px, x, y)


ICONS = {
    "calendar_names": ("A", draw_calendar_names),
}
