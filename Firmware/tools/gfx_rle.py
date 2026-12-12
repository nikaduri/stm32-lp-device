#!/usr/bin/env python3
"""Reference encoder for the GFX_BMP_RLE bitmap format of app/gfx.h.

    from gfx_rle import pack_rows, rle_encode
    plain = pack_rows(pixels, w, h)    # pixels[y][x] truthy = set
    stream = rle_encode(plain)

Packet header n: n & 0x80 -> next byte repeated (n & 0x7F) + 1 times;
otherwise n + 1 literal bytes follow. Runs and literals are 1..128 long.
"""


def pack_rows(pixels, w, h):
    """Row-major, MSB first, rows padded to whole bytes."""
    out = bytearray()
    for y in range(h):
        for bx in range(0, w, 8):
            v = 0
            for i in range(8):
                x = bx + i
                if x < w and pixels[y][x]:
                    v |= 0x80 >> i
            out.append(v)
    return bytes(out)


def rle_encode(data):
    out = bytearray()
    lit = bytearray()
    i, n = 0, len(data)

    def flush():
        while lit:
            chunk = lit[:128]
            out.append(len(chunk) - 1)
            out.extend(chunk)
            del lit[:128]

    while i < n:
        run = 1
        while i + run < n and data[i + run] == data[i] and run < 128:
            run += 1
        if run >= 3:
            flush()
            out.append(0x80 | (run - 1))
            out.append(data[i])
            i += run
        else:
            lit.extend(data[i:i + run])
            i += run
    flush()
    return bytes(out)


if __name__ == "__main__":
    import sys
    sample = bytes([0, 0, 0, 0, 1, 2, 3, 0xFF, 0xFF, 0xFF])
    enc = rle_encode(sample)
    print(enc.hex())
    sys.exit(0)
