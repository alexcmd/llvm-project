# Prints the short import members of an import library, sorted by symbol:
# "<symbol> <type> <name type> ord=<n>|hint=<n> [<strings after the DLL name>]".
import struct
import sys

TYPES = {0: "code", 1: "data", 2: "const"}
NAMETYPES = {0: "ordinal", 1: "name", 2: "noprefix", 3: "undecorate", 4: "exportas"}

data = open(sys.argv[1], "rb").read()
assert data[:8] == b"!<arch>\n"
pos, out = 8, []
while pos + 60 <= len(data):
    size = int(data[pos + 48:pos + 58].decode().strip())
    body = data[pos + 60:pos + 60 + size]
    pos += 60 + size + (size & 1)
    if len(body) < 20 or body[:4] != b"\0\0\xff\xff":
        continue
    hint, bits = struct.unpack_from("<HH", body, 16)
    strings = body[20:].split(b"\0")
    sym, extra = strings[0].decode(), [s.decode() for s in strings[2:] if s]
    nt = NAMETYPES[(bits >> 2) & 7]
    num = ("ord=%d" if nt == "ordinal" else "hint=%d") % hint
    out.append(" ".join([sym, TYPES[bits & 3], nt, num] + extra))
for line in sorted(out):
    print(line)
