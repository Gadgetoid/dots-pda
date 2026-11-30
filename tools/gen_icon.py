import struct
import sys

PALETTE = [
    (0, 0, 0),
    (0x12, 0x14, 0x1C),
    (255, 255, 255),
    (0x38, 0xE8, 0xD1),
    (0xA8, 0xF6, 0xEC),
    (0xAB, 0x8E, 0xFE),
    (0xD8, 0xCC, 0xFF),
    (0xEC, 0x9F, 0x07),
    (0xFF, 0xD2, 0x7A),
    (0x1D, 0x9E, 0x8E),
    (0x6E, 0x55, 0xC4),
    (0xA8, 0x6E, 0x00),
]
OUTLINE = 1
HALO = 2
DOTS = {"teal": (3, 4, 9), "purple": (5, 6, 10), "orange": (7, 8, 11)}


def shapes(size):
    scale = size / 32.0
    r = 5.4 * scale
    left, right, top, bottom = 8.5 * scale, 23.5 * scale, 9.5 * scale, 22.5 * scale
    return r, [
        ("teal", left, top),
        ("teal", right, top),
        ("purple", left, bottom),
        ("orange", right, bottom),
    ], (left, right, top)


def colour_at(size, x, y):
    r, dots, (left, right, top) = shapes(size)
    samples = {}
    for sy in range(4):
        for sx in range(4):
            px = x + (sx + 0.5) / 4
            py = y + (sy + 0.5) / 4
            hit = None
            for name, cx, cy in dots:
                if (px - cx) ** 2 + (py - cy) ** 2 <= r * r:
                    hit = (name, cx, cy)
                    break
            if hit is None and left <= px <= right and abs(py - top) <= r:
                hit = ("teal", px, top)
            if hit:
                samples[hit[0]] = samples.get(hit[0], 0) + 1
                best = hit
    if sum(samples.values()) < 8:
        return None
    name = max(samples, key=samples.get)
    base, light, dark = DOTS[name]
    cx, cy = [(dx, dy) for n, dx, dy in dots if n == name][0]
    if name == "teal":
        cx = min(max(x + 0.5, left), right)
    dx = x + 0.5 - (cx - r * 0.3)
    dy = y + 0.5 - (cy - r * 0.35)
    if dx * dx + dy * dy < (r * 0.42) ** 2:
        return light
    dx = x + 0.5 - cx
    dy = y + 0.5 - cy
    if dy > r * 0.35 and dx * dx + dy * dy > (r * 0.62) ** 2:
        return dark
    return base


def render(size, halo):
    pixels = [[colour_at(size, x, y) for x in range(size)] for y in range(size)]

    def near(grid, x, y, test):
        for dy in (-1, 0, 1):
            for dx in (-1, 0, 1):
                nx, ny = x + dx, y + dy
                if 0 <= nx < size and 0 <= ny < size and test(grid[ny][nx]):
                    return True
        return False

    outlined = [row[:] for row in pixels]
    for y in range(size):
        for x in range(size):
            if pixels[y][x] is None and near(pixels, x, y, lambda value: value not in (None, OUTLINE, HALO)):
                outlined[y][x] = OUTLINE
    if halo:
        haloed = [row[:] for row in outlined]
        for y in range(size):
            for x in range(size):
                if outlined[y][x] is None and near(outlined, x, y, lambda value: value == OUTLINE):
                    haloed[y][x] = HALO
        outlined = haloed
    return outlined


def bitmap(size, pixels):
    header = struct.pack("<IiiHHIIiiII", 40, size, size * 2, 1, 4, 0, 0, 0, 0, 16, 0)
    palette = b"".join(struct.pack("BBBB", b, g, r, 0) for r, g, b in PALETTE + [(0, 0, 0)] * (16 - len(PALETTE)))
    row_bytes = ((size * 4 + 31) // 32) * 4
    mask_bytes = ((size + 31) // 32) * 4
    xor = b""
    mask = b""
    for y in range(size - 1, -1, -1):
        row = bytearray(row_bytes)
        bits = bytearray(mask_bytes)
        for x in range(size):
            value = pixels[y][x]
            index = 0 if value is None else value
            row[x // 2] |= index << (0 if x & 1 else 4)
            if value is None:
                bits[x // 8] |= 0x80 >> (x % 8)
        xor += bytes(row)
        mask += bytes(bits)
    return header + palette + xor + mask


def main():
    images = [(32, bitmap(32, render(32, True))), (16, bitmap(16, render(16, False)))]
    out = struct.pack("<HHH", 0, 1, len(images))
    offset = 6 + 16 * len(images)
    entries = b""
    data = b""
    for size, image in images:
        entries += struct.pack("<BBBBHHII", size, size, 16, 0, 1, 4, len(image), offset + len(data))
        data += image
    open(sys.argv[1], "wb").write(out + entries + data)
    for row in render(32, True):
        print("".join(" " if value is None else ".#abcdefghij"[value] for value in row))


if __name__ == "__main__":
    main()
