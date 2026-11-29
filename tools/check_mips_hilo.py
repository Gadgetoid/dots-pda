import os
import re
import shutil
import subprocess
import sys


def tools_folder():
    if os.environ.get("LLVM_BIN"):
        return os.path.join(os.environ["LLVM_BIN"], "")
    found = shutil.which("llvm-objdump")
    if found:
        return os.path.join(os.path.dirname(found), "")
    return "/opt/homebrew/opt/llvm/bin/"


TOOLS = tools_folder()
STORES = ("sb", "sh", "sw", "sd", "swl", "swr", "swc1", "sdc1")
NO_WRITE = ("b", "j", "teq", "tne", "tge", "tlt", "sync", "nop", "syscall", "break", "mt")


def run(*command):
    return subprocess.run([TOOLS + command[0], *command[1:]], capture_output=True, text=True).stdout.splitlines()


def main(elf):
    sections = {}
    for line in run("llvm-objdump", "-h", elf):
        parts = line.split()
        if len(parts) >= 4 and parts[1].startswith("."):
            start = int(parts[3], 16)
            sections[parts[1]] = (start, start + int(parts[2], 16))

    addresses = {}
    functions = []
    for line in run("llvm-nm", "-n", elf):
        parts = line.split()
        if len(parts) == 3:
            addresses[parts[2]] = int(parts[0], 16)
            if parts[1] in "Tt":
                functions.append((int(parts[0], 16), parts[2]))

    def section_of(name):
        if name in sections:
            return name
        address = addresses.get(name)
        if address is None:
            return None
        for section, (low, top) in sections.items():
            if low <= address < top:
                return section
        return None

    def function_at(address):
        name = "?"
        for start, symbol in functions:
            if start > address:
                break
            name = symbol
        return name

    relocations = {}
    for line in run("llvm-readobj", "--relocations", elf):
        match = re.match(r"\s*0x([0-9A-F]+) R_MIPS_(HI16|LO16) (\S+)", line)
        if match:
            relocations[int(match.group(1), 16)] = (match.group(2), match.group(3))

    high_parts = {}
    suspect = 0
    for line in run("llvm-objdump", "-d", "--no-show-raw-insn", elf):
        if line.endswith(">:"):
            high_parts = {}
            continue
        match = re.match(r"^\s*([0-9a-f]+):\s+(\w+)\s*(.*)$", line)
        if not match:
            continue
        address = int(match.group(1), 16)
        op, args = match.group(2), match.group(3)
        relocation = relocations.get(address)
        written = args.split(",")[0].strip() if args else ""

        if op == "lui" and relocation and relocation[0] == "HI16":
            high_parts[written] = int(args.split(",")[1].strip(), 0) << 16
            continue

        if relocation and relocation[0] == "LO16":
            memory = re.match(r"(\$\w+), (-?0x[0-9a-f]+|-?\d+)\((\$\w+)\)", args)
            immediate = re.match(r"(\$\w+), (\$\w+), (-?0x[0-9a-f]+|-?\d+)$", args)
            base = offset = None
            if memory:
                base, offset = memory.group(3), int(memory.group(2), 0)
            elif immediate:
                base, offset = immediate.group(2), int(immediate.group(3), 0)
            section = section_of(relocation[1])
            if base in high_parts and section:
                target = high_parts[base] + offset
                low, top = sections[section]
                if not low <= target < top:
                    suspect += 1
                    print(f"{address:08x} {function_at(address)}: {op} {args} -> {target:#x}, outside {section} {low:#x}-{top:#x}")

        if op in STORES or op.startswith(NO_WRITE):
            continue
        high_parts.pop(written, None)

    print(f"{suspect} suspect accesses")
    return 1 if suspect else 0


sys.exit(main(sys.argv[1]))
