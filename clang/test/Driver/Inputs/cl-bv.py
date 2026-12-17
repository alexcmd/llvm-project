# Checks the pass list of cl /Bv: the versions start in the same column after
# the directory, as cl aligns them; nothing but the driver and lld-link.
import ntpath
import re
import sys

lines = open(sys.argv[1], encoding="utf-8", errors="replace").read().splitlines()
start = lines.index("Compiler Passes:") + 1
passes = lines[start : lines.index("", start)]
columns = set()
names = []
for line in passes:
    path, gap, version = re.fullmatch(
        r" (\S.*?):( +)Version (\d+\.\d+\.\d+\.\d+)", line
    ).groups()
    name = ntpath.basename(path)
    names.append(name)
    columns.add(max(len(name) + 1 + len(gap), 15))
    assert gap == " " * max(1, 14 - len(name)), line
assert columns == {15}, passes
assert "clang" in names[0], passes
assert names[1:] in ([], ["lld-link.exe"], ["lld-link"]), passes
