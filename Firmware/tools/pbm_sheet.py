#!/usr/bin/env python3
"""Contact sheet of the host-test frame dumps (needs Pillow).

    make test && python tools/pbm_sheet.py build/screens.png [pattern]

pattern defaults to build/test/ui_*.pbm. Pixels are drawn like the two-colour
panel (rows 0..15 yellow, the rest blue, a dark gap between), 3x, with each
file's name above it.
"""
import glob
import os
import sys
from PIL import Image, ImageDraw


def load(path):
    rows = [l for l in open(path).read().split("\n")[2:] if l]
    img = Image.new("RGB", (128, 64))
    for y, r in enumerate(rows):
        on = (255, 214, 60) if y < 16 else (120, 200, 255)
        for x, ch in enumerate(r):
            img.putpixel((x, y), on if ch == "1" else (8, 10, 16))
    return img


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else "build/screens.png"
    pattern = sys.argv[2] if len(sys.argv) > 2 else "build/test/ui_*.pbm"
    files = sorted(glob.glob(pattern))
    s, cols = 3, 3
    rows = max(1, (len(files) + cols - 1) // cols)
    sheet = Image.new("RGB", (cols * (128 * s + 16) + 16, rows * (64 * s + 34) + 16), (40, 40, 46))
    d = ImageDraw.Draw(sheet)
    for i, p in enumerate(files):
        x = 16 + (i % cols) * (128 * s + 16)
        y = 16 + (i // cols) * (64 * s + 34)
        sheet.paste(load(p).resize((128 * s, 64 * s), Image.NEAREST), (x, y + 18))
        d.line((x, y + 18 + 16 * s, x + 128 * s - 1, y + 18 + 16 * s), fill=(0, 0, 0))   # the panel's gap
        d.text((x, y + 2), os.path.basename(p)[:-4], fill=(230, 230, 230))
    sheet.save(out)
    print(out, len(files), "frames")


if __name__ == "__main__":
    main()
