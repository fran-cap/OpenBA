"""tools/ext_icons/largepages.py -- the white pictogram for ext.large_pages (class A). Programmer art, our own.

Same conventions as hitch.py: each draw(px) paints the 12 x 12 interior (x, y in [2, 13]) of a 16 x 16
tile. '#' = white, 'k' = the dark accent, '.' = leave the tier colour showing.
"""

WHITE = (255, 255, 255, 255)
DARK = (42, 42, 42, 255)


def _paint(px, rows):
    assert len(rows) == 12 and all(len(r) == 12 for r in rows), rows
    for j, row in enumerate(rows):
        for i, ch in enumerate(row):
            if ch == "#":
                px[2 + i, 2 + j] = WHITE
            elif ch == "k":
                px[2 + i, 2 + j] = DARK


def draw_large_pages(px):
    """One big page with a folded corner beside a column of small ones: a few large pages for many small."""
    _paint(px, [
        "............",
        "##.######...",
        "##.######k..",
        "...######kk.",
        "##.#########",
        "##.#########",
        "...##kkkkk##",
        "##.#########",
        "##.##kkkkk##",
        "...#########",
        "##.#########",
        "##..........",
    ])


ICONS = {
    "large_pages": ("A", draw_large_pages),
}
