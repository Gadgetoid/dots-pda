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
elf = sys.argv[1]

sections = {}
for line in subprocess.run([TOOLS + "llvm-objdump", "-h", elf], capture_output=True, text=True).stdout.splitlines():
    parts = line.split()
    if len(parts) >= 4 and parts[1].startswith("."):
        sections[parts[1]] = (int(parts[3], 16), int(parts[3], 16) + int(parts[2], 16))

relocs = {}
for line in subprocess.run([TOOLS + "llvm-readobj", "--relocations", elf], capture_output=True, text=True).stdout.splitlines():
    match = re.match(r"\s*0x([0-9A-F]+) R_MIPS_(HI16|LO16) (\S+)", line)
    if match:
        relocs[int(match.group(1), 16)] = (match.group(2), match.group(3))

symbols = []
for line in subprocess.run([TOOLS + "llvm-nm", "-n", elf], capture_output=True, text=True).stdout.splitlines():
    parts = line.split()
    if len(parts) == 3 and parts[1] in "Tt":
        symbols.append((int(parts[0], 16), parts[2]))


def function_at(address):
    name = "?"
    for start, symbol in symbols:
        if start > address:
            break
        name = symbol
    return name


hi = {}
bad = 0
for line in subprocess.run([TOOLS + "llvm-objdump", "-d", "--no-show-raw-insn", elf], capture_output=True, text=True).stdout.splitlines():
    if line.endswith(">:"):
        hi = {}
        continue
    match = re.match(r"^\s*([0-9a-f]+):\s+(\w+)\s+(.*)$", line)
    if not match:
        continue
    address = int(match.group(1), 16)
    op, args = match.group(2), match.group(3)
    reloc = relocs.get(address)
    if op == "lui" and reloc and reloc[0] == "HI16":
        register, value = [a.strip() for a in args.split(",")]
        hi[register] = (int(value, 0) << 16, reloc[1])
        continue
    if reloc and reloc[0] == "LO16":
        memory = re.match(r"(\$\w+), (-?0x[0-9a-f]+|-?\d+)\((\$\w+)\)", args)
        immediate = re.match(r"(\$\w+), (\$\w+), (-?0x[0-9a-f]+|-?\d+)$", args)
        if memory:
            base, offset = memory.group(3), int(memory.group(2), 0)
        elif immediate:
            base, offset = immediate.group(2), int(immediate.group(3), 0)
        else:
            continue
        if base not in hi:
            continue
        high = hi[base][0]
        section = reloc[1]
        target = high + offset
        if section in sections:
            low, top = sections[section]
            if not low <= target < top:
                bad += 1
                print(f"{address:08x} {function_at(address)}: {op} {args} -> {target:#x}, outside {section} {low:#x}-{top:#x}")
print(f"{bad} suspect accesses")
sys.exit(1 if bad else 0)
