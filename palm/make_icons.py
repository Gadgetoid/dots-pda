import os
import struct
import sys
import zlib

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "tools"))

import gen_icon


def write_png(path, width, height, rows):
    raw = b"".join(b"\0" + bytes(row) for row in rows)

    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body))

    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b"")
    with open(path, "wb") as output:
        output.write(png)


def icon(path, width, height, art_size, halo):
    art = gen_icon.render(art_size, halo)
    left = (width - art_size) // 2
    top = (height - art_size) // 2
    rows = []
    for y in range(height):
        row = bytearray()
        for x in range(width):
            value = None
            if 0 <= x - left < art_size and 0 <= y - top < art_size:
                value = art[y - top][x - left]
            if value is None:
                row += bytes((0, 0, 0, 0))
            else:
                row += bytes(gen_icon.PALETTE[value]) + b"\xff"
        rows.append(row)
    write_png(path, width, height, rows)


def main():
    directory = os.path.dirname(os.path.abspath(__file__))
    icon(os.path.join(directory, "icon.png"), 64, 44, 44, True)
    icon(os.path.join(directory, "icon-small.png"), 30, 18, 18, False)


if __name__ == "__main__":
    main()
