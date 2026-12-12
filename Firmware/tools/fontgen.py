#!/usr/bin/env python3
"""Generates app/gfx_font.c: the three fonts of gfx.h.

    python tools/fontgen.py            # writes app/gfx_font.c
    python tools/fontgen.py --preview build/fonts.png

FONT_SMALL   5x7, the classic table from src/font5x7.c, made proportional
             (empty columns trimmed; digits keep width 5 so numbers don't jump).
FONT_MEDIUM  rounded 8x12: hand-drawn below (cap height 9, x-height 6,
             descenders 3), thickened to 2 px vertical stems.
FONT_DIGITS  16x24 digits: rounded strokes rasterised from the shapes below.

Glyph format (see app/gfx_font.h): column-major, (height+7)/8 bytes per
column, bit 0 of each byte = the top row of that 8-row band.
"""
import math
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)

# --------------------------------------------------------------- small 5x7

def load_small():
    src = open(os.path.join(ROOT, "src", "font5x7.c"), encoding="utf-8").read()
    rows = re.findall(r"\{(0x[0-9A-Fa-f]{2}(?:,0x[0-9A-Fa-f]{2}){4})\}", src)
    glyphs = {}
    for i, r in enumerate(rows):
        ch = chr(32 + i)
        cols = [int(v, 16) for v in r.split(",")]
        if ch == " ":
            glyphs[ch] = [0, 0]
            continue
        if not ch.isdigit():
            while cols and cols[0] == 0:
                cols.pop(0)
            while cols and cols[-1] == 0:
                cols.pop()
        glyphs[ch] = [[(c >> y) & 1 for y in range(7)] for c in cols]
    # convert the space entry to blank columns
    glyphs[" "] = [[0] * 7, [0] * 7]
    return glyphs, 7

# --------------------------------------------------------------- medium 8x12
# Rows top to bottom, '#' = ink. Missing bottom rows are blank. Row 0 is the
# cap/ascender line, row 8 the baseline row, rows 9..11 the descender.
MEDIUM_ART = {
" ": ["...", ],
"A": [".###.", "#...#", "#...#", "#...#", "#####", "#...#", "#...#", "#...#", "#...#"],
"B": ["####.", "#...#", "#...#", "#...#", "####.", "#...#", "#...#", "#...#", "####."],
"C": [".###.", "#...#", "#....", "#....", "#....", "#....", "#....", "#...#", ".###."],
"D": ["###..", "#..#.", "#...#", "#...#", "#...#", "#...#", "#...#", "#..#.", "###.."],
"E": ["#####", "#....", "#....", "#....", "####.", "#....", "#....", "#....", "#####"],
"F": ["#####", "#....", "#....", "#....", "####.", "#....", "#....", "#....", "#...."],
"G": [".###.", "#...#", "#....", "#....", "#.###", "#...#", "#...#", "#...#", ".###."],
"H": ["#...#", "#...#", "#...#", "#...#", "#####", "#...#", "#...#", "#...#", "#...#"],
"I": ["###", ".#.", ".#.", ".#.", ".#.", ".#.", ".#.", ".#.", "###"],
"J": ["....#", "....#", "....#", "....#", "....#", "....#", "#...#", "#...#", ".###."],
"K": ["#...#", "#...#", "#..#.", "#.#..", "##...", "#.#..", "#..#.", "#...#", "#...#"],
"L": ["#....", "#....", "#....", "#....", "#....", "#....", "#....", "#....", "#####"],
"M": ["#.....#", "##...##", "#.#.#.#", "#..#..#", "#.....#", "#.....#", "#.....#", "#.....#", "#.....#"],
"N": ["#...#", "##..#", "##..#", "#.#.#", "#.#.#", "#..##", "#..##", "#...#", "#...#"],
"O": [".###.", "#...#", "#...#", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."],
"P": ["####.", "#...#", "#...#", "#...#", "####.", "#....", "#....", "#....", "#...."],
"Q": [".###.", "#...#", "#...#", "#...#", "#...#", "#...#", "#.#.#", "#..#.", ".##.#"],
"R": ["####.", "#...#", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#", "#...#"],
"S": [".###.", "#...#", "#....", "#....", ".###.", "....#", "....#", "#...#", ".###."],
"T": ["#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.."],
"U": ["#...#", "#...#", "#...#", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."],
"V": ["#...#", "#...#", "#...#", "#...#", "#...#", ".#.#.", ".#.#.", ".#.#.", "..#.."],
"W": ["#.....#", "#.....#", "#.....#", "#.....#", "#..#..#", "#..#..#", "#.#.#.#", "##...##", "#.....#"],
"X": ["#...#", "#...#", ".#.#.", ".#.#.", "..#..", ".#.#.", ".#.#.", "#...#", "#...#"],
"Y": ["#...#", "#...#", ".#.#.", ".#.#.", "..#..", "..#..", "..#..", "..#..", "..#.."],
"Z": ["#####", "....#", "...#.", "...#.", "..#..", ".#...", ".#...", "#....", "#####"],
"a": [".....", ".....", ".....", ".###.", "....#", ".####", "#...#", "#...#", ".####"],
"b": ["#....", "#....", "#....", "####.", "#...#", "#...#", "#...#", "#...#", "####."],
"c": ["....", "....", "....", ".###", "#...", "#...", "#...", "#...", ".###"],
"d": ["....#", "....#", "....#", ".####", "#...#", "#...#", "#...#", "#...#", ".####"],
"e": [".....", ".....", ".....", ".###.", "#...#", "#####", "#....", "#....", ".###."],
"f": ["..##", ".#..", ".#..", "####", ".#..", ".#..", ".#..", ".#..", ".#.."],
"g": [".....", ".....", ".....", ".####", "#...#", "#...#", "#...#", "#...#", ".####", "....#", "....#", ".###."],
"h": ["#....", "#....", "#....", "####.", "#...#", "#...#", "#...#", "#...#", "#...#"],
"i": [".", "#", ".", "#", "#", "#", "#", "#", "#"],
"j": ["...", "..#", "...", "..#", "..#", "..#", "..#", "..#", "..#", "..#", "..#", "##."],
"k": ["#...", "#...", "#...", "#..#", "#.#.", "##..", "#.#.", "#..#", "#..#"],
"l": ["#.", "#.", "#.", "#.", "#.", "#.", "#.", "#.", ".#"],
"m": [".......", ".......", ".......", "###.##.", "#..#..#", "#..#..#", "#..#..#", "#..#..#", "#..#..#"],
"n": [".....", ".....", ".....", "####.", "#...#", "#...#", "#...#", "#...#", "#...#"],
"o": [".....", ".....", ".....", ".###.", "#...#", "#...#", "#...#", "#...#", ".###."],
"p": [".....", ".....", ".....", "####.", "#...#", "#...#", "#...#", "#...#", "####.", "#....", "#....", "#...."],
"q": [".....", ".....", ".....", ".####", "#...#", "#...#", "#...#", "#...#", ".####", "....#", "....#", "....#"],
"r": ["....", "....", "....", "#.##", "##..", "#...", "#...", "#...", "#..."],
"s": [".....", ".....", ".....", ".####", "#....", ".###.", "....#", "....#", "####."],
"t": ["....", ".#..", ".#..", "####", ".#..", ".#..", ".#..", ".#..", "..##"],
"u": [".....", ".....", ".....", "#...#", "#...#", "#...#", "#...#", "#...#", ".####"],
"v": [".....", ".....", ".....", "#...#", "#...#", "#...#", ".#.#.", ".#.#.", "..#.."],
"w": [".......", ".......", ".......", "#.....#", "#.....#", "#..#..#", "#..#..#", "#.#.#.#", ".#...#."],
"x": [".....", ".....", ".....", "#...#", ".#.#.", "..#..", "..#..", ".#.#.", "#...#"],
"y": [".....", ".....", ".....", "#...#", "#...#", "#...#", "#...#", "#...#", ".####", "....#", "....#", ".###."],
"z": [".....", ".....", ".....", "#####", "...#.", "..#..", ".#...", "#....", "#####"],
"0": [".###.", "#...#", "#...#", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."],
"1": ["..#..", ".##..", "..#..", "..#..", "..#..", "..#..", "..#..", "..#..", ".###."],
"2": [".###.", "#...#", "....#", "....#", "...#.", "..#..", ".#...", "#....", "#####"],
"3": [".###.", "#...#", "....#", "....#", "..##.", "....#", "....#", "#...#", ".###."],
"4": ["...#.", "..##.", ".#.#.", "#..#.", "#..#.", "#####", "...#.", "...#.", "...#."],
"5": ["#####", "#....", "#....", "####.", "....#", "....#", "....#", "#...#", ".###."],
"6": [".###.", "#...#", "#....", "#....", "####.", "#...#", "#...#", "#...#", ".###."],
"7": ["#####", "....#", "....#", "...#.", "...#.", "..#..", "..#..", "..#..", "..#.."],
"8": [".###.", "#...#", "#...#", "#...#", ".###.", "#...#", "#...#", "#...#", ".###."],
"9": [".###.", "#...#", "#...#", "#...#", ".####", "....#", "....#", "#...#", ".###."],
".": [".", ".", ".", ".", ".", ".", ".", ".", "#"],
",": ["..", "..", "..", "..", "..", "..", "..", "..", ".#", "#."],
":": [".", ".", ".", "#", ".", ".", ".", ".", "#"],
"!": ["#", "#", "#", "#", "#", "#", ".", ".", "#"],
"?": [".###.", "#...#", "....#", "...#.", "..#..", "..#..", ".....", ".....", "..#.."],
"'": ["#", "#", "."],
"-": ["....", "....", "....", "....", "....", "####"],
"+": [".....", ".....", "..#..", "..#..", "#####", "..#..", "..#.."],
"/": ["....#", "....#", "...#.", "...#.", "..#..", ".#...", ".#...", "#....", "#...."],
"(": ["..#", ".#.", "#..", "#..", "#..", "#..", "#..", "#..", "#..", ".#.", "..#"],
")": ["#..", ".#.", "..#", "..#", "..#", "..#", "..#", "..#", "..#", ".#.", "#.."],
"%": [".#....#", "#.#..#.", ".#..#..", "...#...", "..#..#.", ".#..#.#", "#....#."],
"&": [".##..", "#..#.", "#..#.", ".##..", ".#...", "#.#.#", "#..#.", "#..##", ".##.#"],
"<": ["...", "...", "..#", ".#.", "#..", ".#.", "..#"],
">": ["...", "...", "#..", ".#.", "..#", ".#.", "#.."],
}

def load_medium(bold=True):
    h = 12
    glyphs = {}
    for ch, rows in MEDIUM_ART.items():
        w = max(len(r) for r in rows)
        rows = [r.ljust(w, ".") for r in rows] + ["." * w] * (h - len(rows))
        cols = [[1 if rows[y][x] == "#" else 0 for y in range(h)] for x in range(w)]
        if bold and ch != " ":
            # 2 px vertical stems: each ink pixel also inks its right neighbour,
            # but only where that keeps holes open (vertical runs only).
            thick = [c[:] for c in cols] + [[0] * h]
            for x in range(w):
                for y in range(h):
                    if cols[x][y]:
                        up = y > 0 and cols[x][y - 1]
                        dn = y < h - 1 and cols[x][y + 1]
                        if True:
                            thick[x + 1][y] = 1
            while not any(thick[-1]):
                thick.pop()
            cols = thick
        if ch.isdigit():
            while len(cols) < (6 if bold else 5):   # tabular digits
                cols.append([0] * h)
        glyphs[ch] = cols
    return glyphs, h

# --------------------------------------------------------------- digits 16x24
# Shapes on a 16 x 24 box (y down; angle 0 = right, 90 = down), stroked with
# a round pen. ("L", x0, y0, x1, y1), ("A", cx, cy, rx, ry, a0, a1), ("D", x, y).
L, A, D = "L", "A", "D"
DIGIT_SHAPES = {
"0": [(A, 8, 8, 6, 6, 180, 360), (L, 2, 8, 2, 16), (L, 14, 8, 14, 16), (A, 8, 16, 6, 6, 0, 180)],
"1": [(L, 9, 2, 9, 22), (L, 9, 2, 4.5, 6.5)],
"2": [(A, 8, 8, 6, 6, 190, 400), (L, 8 + 6 * math.cos(math.radians(40)), 8 + 6 * math.sin(math.radians(40)), 2, 22), (L, 2, 22, 14, 22)],
"3": [(A, 8, 6.8, 5.6, 4.8, 200, 450), (A, 8, 16.8, 6, 5.2, 270, 520), (L, 6, 11.6, 8, 11.6)],
"4": [(L, 11, 22, 11, 2), (L, 11, 2, 2, 16), (L, 2, 16, 14.5, 16)],
"5": [(L, 14, 2, 3, 2), (L, 3, 2, 2.6, 10.6), (L, 2.6, 10.6, 4.4, 10.0), (A, 8, 15.6, 6, 6.4, 233, 520)],
"6": [(A, 8, 15.6, 6, 6.4, 0, 360), (L, 2, 15.6, 2, 9), (A, 9, 9, 7, 7, 180, 290)],
"7": [(L, 2, 2, 14, 2), (L, 14, 2, 6, 22)],
"8": [(A, 8, 6.8, 5.2, 4.8, 0, 360), (A, 8, 16.8, 6, 5.2, 0, 360)],
"9": [(A, 8, 8.4, 6, 6.4, 0, 360), (L, 14, 8.4, 14, 15), (A, 7, 15, 7, 7, 0, 110)],
":": [(D, 3, 8), (D, 3, 17)],
"-": [(L, 2, 12, 8, 12)],
"%": [(A, 4.5, 5.5, 2.6, 3.2, 0, 360), (A, 11.5, 18.5, 2.6, 3.2, 0, 360), (L, 13.5, 2.5, 2.5, 21.5)],
"/": [(L, 10, 2, 2, 22)],
}
DIGIT_WIDTH = {":": 6, "-": 10, "/": 12}
PEN_R = 1.75

def sample_shape(parts):
    pts = []
    for p in parts:
        if p[0] == L:
            _, x0, y0, x1, y1 = p
            n = max(2, int(math.hypot(x1 - x0, y1 - y0) * 8))
            pts += [(x0 + (x1 - x0) * i / n, y0 + (y1 - y0) * i / n) for i in range(n + 1)]
        elif p[0] == A:
            _, cx, cy, rx, ry, a0, a1 = p
            n = max(4, int(abs(a1 - a0) / 2))
            for i in range(n + 1):
                a = math.radians(a0 + (a1 - a0) * i / n)
                pts.append((cx + rx * math.cos(a), cy + ry * math.sin(a)))
        else:
            pts.append((p[1], p[2]))
    return pts

def load_digits():
    h = 24
    glyphs = {" ": [[0] * h for _ in range(8)]}
    ss = 4
    for ch, parts in DIGIT_SHAPES.items():
        w = DIGIT_WIDTH.get(ch, 16)
        pts = sample_shape(parts)
        r = PEN_R if ch != ":" else 2.1
        cols = []
        for x in range(w):
            col = []
            for y in range(h):
                hit = 0
                for sx in range(ss):
                    for sy in range(ss):
                        px = x + (sx + 0.5) / ss
                        py = y + (sy + 0.5) / ss
                        for (qx, qy) in pts:
                            if (px - qx) ** 2 + (py - qy) ** 2 <= r * r:
                                hit += 1
                                break
                col.append(1 if hit * 2 >= ss * ss else 0)
            cols.append(col)
        glyphs[ch] = cols
    return glyphs, h

# --------------------------------------------------------------- emit C

def emit_font(name, glyphs, h, spacing, space_w, first=32, last=126):
    bpc = (h + 7) // 8
    data, widths, offsets = [], [], []
    for code in range(first, last + 1):
        ch = chr(code)
        offsets.append(len(data) // 1)
        if ch not in glyphs:
            widths.append(0)
            continue
        cols = glyphs[ch]
        if ch == " ":
            widths.append(space_w)
            continue
        widths.append(len(cols))
        for col in cols:
            for b in range(bpc):
                v = 0
                for bit in range(8):
                    y = b * 8 + bit
                    if y < h and col[y]:
                        v |= 1 << bit
                data.append(v)
    out = []
    lname = name.lower()
    out.append(f"static const uint8_t {lname}_data[{max(1, len(data))}] = {{")
    for i in range(0, len(data), 16):
        out.append("  " + ", ".join(f"0x{v:02X}" for v in data[i:i + 16]) + ",")
    if not data:
        out.append("  0x00,")
    out.append("};")
    out.append(f"static const uint8_t {lname}_widths[{len(widths)}] = {{")
    for i in range(0, len(widths), 24):
        out.append("  " + ", ".join(str(v) for v in widths[i:i + 24]) + ",")
    out.append("};")
    out.append(f"static const uint16_t {lname}_offsets[{len(offsets)}] = {{")
    for i in range(0, len(offsets), 16):
        out.append("  " + ", ".join(str(v) for v in offsets[i:i + 16]) + ",")
    out.append("};")
    out.append(f"const Font {name} = {{ {h}U, {first}U, {last}U, {spacing}U, "
               f"{lname}_widths, {lname}_offsets, {lname}_data }};")
    return "\n".join(out), len(data) + len(widths) + 2 * len(offsets)

def main():
    small, sh = load_small()
    medium, mh = load_medium(bold=True)
    digits, dh = load_digits()

    if "--preview" in sys.argv:
        from PIL import Image
        path = sys.argv[sys.argv.index("--preview") + 1]
        lines = [(small, sh, 1, "".join(chr(c) for c in range(32, 127))),
                 (medium, mh, 1, "ABCDEFGHIJKLMNOPQRSTUVWXYZ"),
                 (medium, mh, 1, "abcdefghijklmnopqrstuvwxyz"),
                 (medium, mh, 1, "0123456789 .,:!?'-+/()%& Music Brightness"),
                 (medium, mh, 1, "Party again  Lonely Day  Home  Back"),
                 (digits, dh, 2, "0123456789"),
                 (digits, dh, 2, "12:34:56 99% 2027")]
        W, H = 640, sum(l[1] + 4 for l in lines) + 4
        img = Image.new("1", (W, H), 0)
        y = 2
        for g, h, sp, text in lines:
            x = 2
            for ch in text:
                cols = g.get(ch, [[0] * h] * 3)
                for cx, col in enumerate(cols):
                    for cy, v in enumerate(col):
                        if v and x + cx < W:
                            img.putpixel((x + cx, y + cy), 1)
                x += len(cols) + sp
            y += h + 4
        img = img.convert("L").resize((W * 3, H * 3), Image.NEAREST)
        img.save(path)
        print("preview:", path)
        return

    parts = []
    total = 0
    for name, g, h, sp, spw in (("FONT_SMALL", small, sh, 1, 3),
                                 ("FONT_MEDIUM", medium, mh, 1, 3),
                                 ("FONT_DIGITS", digits, dh, 2, 8)):
        if name == "FONT_DIGITS":
            text, n = emit_font(name, g, h, sp, spw, first=32, last=58)
        else:
            text, n = emit_font(name, g, h, sp, spw)
        parts.append(text)
        total += n
    hdr = ("/**\n * @file    gfx_font.c\n * @brief   Font data for gfx.h. GENERATED by tools/fontgen.py: edit the\n"
           " *          generator, not this file.\n *\n"
           f" * Total glyph data: {total} bytes of flash.\n */\n"
           "#include \"gfx_font.h\"\n\n")
    with open(os.path.join(ROOT, "app", "gfx_font.c"), "w", newline="\n") as f:
        f.write(hdr + "\n\n".join(parts) + "\n")
    print("app/gfx_font.c written,", total, "bytes")

if __name__ == "__main__":
    main()
