import runpy
import sys


def c_string(text):
    return '"' + text.replace("\\", "\\\\").replace('"', '\\"') + '"'


def main():
    source, output = sys.argv[1], sys.argv[2]
    levels = runpy.run_path(source)
    cols = levels["COLS"]
    rows = levels["ROWS"]
    with open(output, "w") as out:
        out.write("#include \"levels.h\"\n\n")
        out.write(f"const char level_set_name[] = {c_string(levels['SET_NAME'])};\n\n")
        out.write("const level level_list[LEVEL_COUNT] = {\n")
        for name, par, floor, layout in levels["LEVELS"]:
            if len(layout) != rows or any(len(line) != cols for line in layout):
                raise SystemExit(f"{name} is not {cols}x{rows}")
            cells = "".join(layout)
            out.write(f"    {{{c_string(name)}, {par}, {floor}, {c_string(cells)}}},\n")
        out.write("};\n")
    print(f"{len(levels['LEVELS'])} levels, {cols}x{rows}")


main()
