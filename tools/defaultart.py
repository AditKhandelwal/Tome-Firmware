"""Draw Tome's built-in pictures and icons, and convert them to headers.

These are the defaults that work with no SD card: the home picture, the
sleep picture and the home shortcut icons. They are drawn here in code (no
outside artwork, so nothing to license), saved as 1-bit PNGs in tools/art/
for a look, then turned into headers in lib/Text/src/art/ with
tools/imageconvert.py.

Usage:
    python tools/defaultart.py

Grays are drawn as fixed dot patterns (like the mockups), not dithered, so
the pictures look the same every time they are regenerated.

Needs: pip install pillow
"""

from pathlib import Path

from PIL import Image, ImageDraw

import imageconvert

ART_DIR = Path(__file__).resolve().parent / "art"
BLACK, WHITE = 0, 255


# Gray levels as fixed dot patterns: which pixels in each 4 x 4 tile are black.
DOTS = {
    "light": lambda x, y: x % 4 == 0 and y % 4 == 0,                                  # 1 in 16
    "medium": lambda x, y: (x % 4 == 0 and y % 4 == 0) or (x % 4 == 2 and y % 4 == 2),  # 2 in 16
    "half": lambda x, y: (x + y) % 2 == 0,                                            # checkerboard
}


def pattern(img, polygon, gray):
    """Paint the polygon white, then put `gray`'s black dots in it."""
    mask = Image.new("1", img.size, 0)
    ImageDraw.Draw(mask).polygon(polygon, fill=1)
    m = mask.load()
    px = img.load()
    dot = DOTS[gray]
    for y in range(img.size[1]):
        for x in range(img.size[0]):
            if m[x, y]:
                px[x, y] = BLACK if dot(x, y) else WHITE


def home_picture():
    """432 x 176 strip for Home: mountains at dusk, 2 px frame included."""
    w, h = 432, 176
    img = Image.new("L", (w, h), WHITE)
    d = ImageDraw.Draw(img)
    # Coordinates from the mockup (428 x 172 inside the frame), moved in by 2.
    def p(points):
        return [(x + 2, y + 2) for x, y in points]
    d.ellipse([320 + 2 - 24, 52 + 2 - 24, 320 + 2 + 24, 52 + 2 + 24], outline=BLACK, width=2)
    pattern(img, p([(0, 172), (0, 110), (70, 60), (130, 105), (190, 50), (270, 120), (330, 85),
                    (428, 140), (428, 172)]), "medium")
    # Later layers are painted over earlier ones (pattern() whites out its area first).
    pattern(img, p([(0, 172), (0, 140), (90, 96), (170, 150), (250, 104), (340, 152), (428, 118),
                    (428, 172)]), "half")
    d.polygon(p([(0, 172), (0, 160), (140, 138), (260, 166), (428, 150), (428, 172)]), fill=BLACK)
    d.rectangle([0, 0, w - 1, h - 1], outline=BLACK, width=2)
    return img


def sleep_picture():
    """480 x 800 full screen: a moon over mountains, light dotted sky."""
    w, h = 480, 800
    img = Image.new("L", (w, h), WHITE)
    d = ImageDraw.Draw(img)
    pattern(img, [(0, 0), (w, 0), (w, h), (0, h)], "light")
    d.ellipse([330 - 70, 220 - 70, 330 + 70, 220 + 70], fill=WHITE, outline=BLACK, width=3)
    back = [(0, 800), (0, 470), (90, 380), (170, 460), (260, 350), (360, 470), (420, 420),
            (480, 460), (480, 800)]
    pattern(img, back, "medium")
    front = [(0, 800), (0, 560), (110, 500), (200, 580), (300, 520), (400, 600), (480, 560), (480, 800)]
    pattern(img, front, "half")
    d.polygon([(0, 800), (0, 650), (150, 610), (280, 670), (480, 630), (480, 800)], fill=BLACK)
    return img


def icon(draw_fn, size=40, scale=10):
    """Draw at 10x on a 24-unit grid (like the mockup's SVG icons), shrink,
    then cut to pure black/white at 50% so edges stay crisp (no dither dots)."""
    big = Image.new("L", (size * scale, size * scale), WHITE)
    unit = size * scale / 24  # one SVG unit in big pixels
    draw_fn(ImageDraw.Draw(big), lambda v: v * unit, int(2 * unit))
    small = big.resize((size, size), Image.LANCZOS)
    return small.point(lambda v: BLACK if v < 128 else WHITE)


def closed(d, s, pts, width):
    pts = [(s(x), s(y)) for x, y in pts]
    d.line(pts + [pts[0]], fill=BLACK, width=width, joint="curve")


def folder(d, s, w):
    closed(d, s, [(3, 6), (10, 6), (12, 8), (21, 8), (21, 19), (3, 19)], w)


def books(d, s, w):
    closed(d, s, [(4, 4), (10, 4), (10, 20), (4, 20)], w)
    closed(d, s, [(10, 4), (15, 4), (15, 20), (10, 20)], w)
    closed(d, s, [(15, 5), (19, 4), (22, 19), (18, 20)], w)


def cards(d, s, w):
    closed(d, s, [(7, 3), (20, 3), (20, 17), (7, 17)], w)
    d.line([(s(4), s(7)), (s(4), s(21)), (s(17), s(21))], fill=BLACK, width=w, joint="curve")


def sliders(d, s, w):
    for x0, y, x1 in [(4, 7, 14), (18, 7, 20), (4, 17, 6), (10, 17, 20)]:
        d.line([(s(x0), s(y)), (s(x1), s(y))], fill=BLACK, width=w)
    for cx, cy in [(16, 7), (8, 17)]:
        d.ellipse([s(cx - 2), s(cy - 2), s(cx + 2), s(cy + 2)], outline=BLACK, width=w)


def grid(d, s, w):
    for x, y in [(4, 4), (14, 4), (4, 14), (14, 14)]:
        closed(d, s, [(x, y), (x + 6, y), (x + 6, y + 6), (x, y + 6)], w)


def sun(d, s, w):
    d.ellipse([s(8), s(8), s(16), s(16)], outline=BLACK, width=w)
    # Eight rays, 3 units long (shorter ones shrink to dots at 36 px).
    for x0, y0, x1, y1 in [(12, 1, 12, 5), (12, 19, 12, 23), (1, 12, 5, 12), (19, 12, 23, 12),
                           (4.2, 4.2, 6.6, 6.6), (17.4, 17.4, 19.8, 19.8), (4.2, 19.8, 6.6, 17.4),
                           (17.4, 6.6, 19.8, 4.2)]:
        d.line([(s(x0), s(y0)), (s(x1), s(y1))], fill=BLACK, width=w)


def refresh(d, s, w):
    # Most of a circle (an arc) with an arrow head at its top-right end.
    d.arc([s(4), s(4), s(20), s(20)], start=-40, end=280, fill=BLACK, width=w)
    d.line([(s(20), s(4)), (s(20), s(9)), (s(15), s(9))], fill=BLACK, width=w, joint="curve")


def moon(d, s, w):
    # A solid crescent: a black disc with an offset white disc cut out of it.
    d.ellipse([s(3), s(3), s(21), s(21)], fill=BLACK)
    d.ellipse([s(9), s(0), s(25), s(16)], fill=WHITE)


def folder_filled(d, s, w):
    d.polygon([(s(3), s(6)), (s(10), s(6)), (s(12), s(8)), (s(21), s(8)), (s(21), s(19)), (s(3), s(19))], fill=BLACK)


def document(d, s, w):
    closed(d, s, [(6, 3), (15, 3), (19, 7), (19, 21), (6, 21)], w)


def book_file(d, s, w):
    document(d, s, w)
    for y in (12, 16):
        d.line([(s(9), s(y)), (s(16), s(y))], fill=BLACK, width=w)


def contents_list(d, s, w):
    # A table of contents: a dot and a line per entry.
    for y in (6, 12, 18):
        d.ellipse([s(3), s(y - 1.5), s(6), s(y + 1.5)], fill=BLACK)
        d.line([(s(9), s(y)), (s(21), s(y))], fill=BLACK, width=w)


def text_aa(d, s, w):
    # "Aa" as two capital A's, big and small (the fonts have no icon glyphs).
    d.line([(s(2), s(20)), (s(8), s(3)), (s(14), s(20))], fill=BLACK, width=w, joint="curve")
    d.line([(s(4.5), s(14)), (s(11.5), s(14))], fill=BLACK, width=w)
    d.line([(s(13), s(20)), (s(17.5), s(9)), (s(22), s(20))], fill=BLACK, width=w, joint="curve")
    d.line([(s(15), s(16)), (s(20), s(16))], fill=BLACK, width=w)


def bookmark(d, s, w):
    # A ribbon with a notch at the bottom.
    closed(d, s, [(6, 3), (18, 3), (18, 21), (12, 16), (6, 21)], w)


def save_and_convert(img, name):
    ART_DIR.mkdir(exist_ok=True)
    png = ART_DIR / f"{name}.png"
    img.convert("1", dither=Image.NONE).save(png)
    bw = imageconvert.convert(png, img.size[0])  # same width: no resize, pure black/white stays as is
    out = imageconvert.write_header(name, bw, imageconvert.pack(bw), png.name, imageconvert.TEXT_SRC / "art")
    print(f"{png.name} -> {out.name} ({img.size[0]} x {img.size[1]})")


def main():
    save_and_convert(home_picture(), "HomeDefault")
    save_and_convert(sleep_picture(), "SleepDefault")
    for name, fn in [("IconFiles", folder), ("IconLibrary", books), ("IconKioku", cards),
                     ("IconSettings", sliders), ("IconApps", grid)]:
        save_and_convert(icon(fn), name)
    # The Apps screen's tiles use the same drawings, bigger (52 px, as in the mockup).
    for name, fn in [("AppFlyleaf", books), ("AppKioku", cards), ("AppFiles", folder),
                     ("AppSettings", sliders)]:
        save_and_convert(icon(fn, size=52), name)
    # Quick settings buttons, 36 px.
    for name, fn in [("QsLight", sun), ("QsClean", refresh), ("QsSleep", moon),
                     ("QsSettings", sliders)]:
        save_and_convert(icon(fn, size=36), name)
    # Reading menu row, 36 px (Settings reuses QsSettings).
    for name, fn in [("MenuContents", contents_list), ("MenuText", text_aa), ("MenuBookmarks", bookmark)]:
        save_and_convert(icon(fn, size=36), name)
    # Files list, 32 px: folder, book (.epub), deck, any other file.
    for name, fn in [("FileFolder", folder_filled), ("FileBook", book_file), ("FileDeck", cards),
                     ("FileOther", document)]:
        save_and_convert(icon(fn, size=32), name)


if __name__ == "__main__":
    main()
