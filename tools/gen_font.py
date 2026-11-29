import struct
import sys

FIRST = 32
LAST = 126


def read_af(data):
    if data[:4] != b"af!?":
        raise SystemExit("not an .af font")
    flags, glyph_count, contour_count, point_count = struct.unpack_from(">HHHH", data, 4)
    if flags & 0b110:
        raise SystemExit("only narrow fonts with 16-bit totals are supported")
    at = 12
    glyphs = []
    for _ in range(glyph_count):
        codepoint, bbox_x, bbox_y, bbox_w, bbox_h, advance, contours = struct.unpack_from(">HbbBBBB", data, at)
        at += 8
        glyphs.append({"codepoint": codepoint, "advance": advance, "contours": contours})
    lengths = []
    for _ in range(contour_count):
        if flags & 1:
            lengths.append(struct.unpack_from(">H", data, at)[0])
            at += 2
        else:
            lengths.append(data[at])
            at += 1
    index = 0
    for glyph in glyphs:
        outlines = []
        for length in lengths[index : index + glyph["contours"]]:
            points = struct.unpack_from(f">{length * 2}b", data, at)
            at += length * 2
            outlines.append(points)
        glyph["outlines"] = outlines
        index += glyph["contours"]
    return glyphs


def main():
    source, output = sys.argv[1], sys.argv[2]
    glyphs = {glyph["codepoint"]: glyph for glyph in read_af(open(source, "rb").read())}
    advances = []
    contour_starts = []
    contour_lengths = []
    points = []
    for codepoint in range(FIRST, LAST + 1):
        glyph = glyphs.get(codepoint, {"advance": 0, "outlines": []})
        advances.append(glyph["advance"])
        contour_starts.append(len(contour_lengths))
        for outline in glyph["outlines"]:
            contour_lengths.append(len(outline) // 2)
            points.extend(outline)
    contour_starts.append(len(contour_lengths))

    def table(kind, name, values, per_line=16):
        lines = [f"const {kind} {name}[{len(values)}] = {{"]
        for start in range(0, len(values), per_line):
            lines.append("    " + ", ".join(str(value) for value in values[start : start + per_line]) + ",")
        lines.append("};")
        return "\n".join(lines)

    with open(output, "w") as out:
        out.write("#include \"font_data.h\"\n\n")
        out.write(table("uint8_t", "font_advances", advances) + "\n\n")
        out.write(table("uint16_t", "font_contour_starts", contour_starts) + "\n\n")
        out.write(table("uint16_t", "font_contour_lengths", contour_lengths) + "\n\n")
        out.write(table("int8_t", "font_points", points, 24) + "\n")


main()
