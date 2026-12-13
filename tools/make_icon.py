#!/usr/bin/env python3
"""make_icon.py - draws the Android app icon (original art: pixel letters, no game graphics).

Writes android/app/src/main/res: the adaptive icon's foreground (drawable-nodpi, 432x432: 108dp
at 4x, the letters inside the 66dp safe zone), its background colour (values/ic_launcher_colors.xml)
and the legacy square icons (mipmap-*/ic_launcher.png) for Android before 8. Needs Pillow.

    python3 tools/make_icon.py
"""
import os
from PIL import Image, ImageDraw

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "android", "app", "src", "main", "res")
BG = (16, 24, 64)            # deep blue
FACE = (90, 200, 255)        # light blue
SHADE = (40, 110, 220)       # darker blue, the letters' lower half
EDGE = (8, 10, 30)           # outline
SUB = (255, 210, 60)         # yellow: "DUO"

# 7-high pixel letters
FONT = {
    "M": ["10001", "11011", "10101", "10101", "10001", "10001", "10001"],
    "D": ["11110", "10001", "10001", "10001", "10001", "10001", "11110"],
    "U": ["10001", "10001", "10001", "10001", "10001", "10001", "01110"],
    "O": ["01110", "10001", "10001", "10001", "10001", "10001", "01110"],
}


def text_cells(text):
    """the set of (x, y) cells of text, 1 cell between letters"""
    cells = set()
    x0 = 0
    for ch in text:
        for y, row in enumerate(FONT[ch]):
            for x, bit in enumerate(row):
                if bit == "1":
                    cells.add((x0 + x, y))
        x0 += len(FONT[ch][0]) + 1
    return cells, x0 - 1


def draw_text(d, text, cx, top, cell, face, shade):
    cells, width = text_cells(text)
    left = cx - width * cell // 2
    # outline: each cell grown by a third of a cell
    o = max(1, cell // 3)
    for x, y in cells:
        d.rectangle([left + x * cell - o, top + y * cell - o, left + (x + 1) * cell - 1 + o, top + (y + 1) * cell - 1 + o], fill=EDGE)
    for x, y in cells:
        d.rectangle([left + x * cell, top + y * cell, left + (x + 1) * cell - 1, top + (y + 1) * cell - 1],
                    fill=face if y < 4 else shade)
    return 7 * cell


def foreground(size):
    """the letters on a clear canvas of size (the 66/108 middle holds them)"""
    im = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    big = max(2, size * 44 // 108 // 11)
    small = max(1, big * 2 // 5)
    h = 7 * big + small * 3 + 7 * small
    top = (size - h) // 2
    draw_text(d, "MM", size // 2, top, big, FACE, SHADE)
    draw_text(d, "DUO", size // 2, top + 7 * big + small * 3, small, SUB, (230, 160, 30))
    return im


def legacy(size):
    """the pre-Android 8 icon: a rounded square with the letters"""
    im = Image.new("RGBA", (size, size), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle([0, 0, size - 1, size - 1], radius=size // 6, fill=BG + (255,))
    fg = foreground(size * 108 // 72).resize((size * 108 // 72,) * 2, Image.NEAREST)
    off = (size - fg.size[0]) // 2
    im.alpha_composite(fg, (off, off)) if off >= 0 else im.alpha_composite(fg.crop((-off, -off, -off + size, -off + size)))
    return im


def main():
    os.makedirs(os.path.join(ROOT, "drawable-nodpi"), exist_ok=True)
    foreground(432).save(os.path.join(ROOT, "drawable-nodpi", "ic_launcher_foreground.png"))
    for name, px in (("mdpi", 48), ("hdpi", 72), ("xhdpi", 96), ("xxhdpi", 144), ("xxxhdpi", 192)):
        d = os.path.join(ROOT, "mipmap-" + name)
        os.makedirs(d, exist_ok=True)
        legacy(px).save(os.path.join(d, "ic_launcher.png"))
    os.makedirs(os.path.join(ROOT, "values"), exist_ok=True)
    with open(os.path.join(ROOT, "values", "ic_launcher_colors.xml"), "w") as f:
        f.write('<?xml version="1.0" encoding="utf-8"?>\n<resources>\n'
                '    <color name="ic_launcher_background">#%02X%02X%02X</color>\n</resources>\n' % BG)
    os.makedirs(os.path.join(ROOT, "mipmap-anydpi-v26"), exist_ok=True)
    with open(os.path.join(ROOT, "mipmap-anydpi-v26", "ic_launcher.xml"), "w") as f:
        f.write('<?xml version="1.0" encoding="utf-8"?>\n'
                '<adaptive-icon xmlns:android="http://schemas.android.com/apk/res/android">\n'
                '    <background android:drawable="@color/ic_launcher_background" />\n'
                '    <foreground android:drawable="@drawable/ic_launcher_foreground" />\n'
                '</adaptive-icon>\n')


if __name__ == "__main__":
    main()
