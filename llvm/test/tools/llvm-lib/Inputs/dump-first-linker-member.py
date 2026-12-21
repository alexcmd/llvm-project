# Prints the symbols of an archive's first linker member ("/") in the order
# they are stored, one per line (llvm-nm --print-armap shows the sorted
# second linker member of a COFF archive). Bytes outside printable ASCII are
# written as \xNN (the import descriptor's thunk data symbol starts with
# \x7f).
import struct
import sys

d = open(sys.argv[1], "rb").read()
assert d[:8] == b"!<arch>\n"
size = int(d[8 + 48 : 8 + 58].decode().strip())
body = d[8 + 60 : 8 + 60 + size]
n = struct.unpack_from(">I", body, 0)[0]
names = body[4 + 4 * n :].split(b"\0")[:n]
for s in names:
    print("".join(chr(c) if 32 < c < 127 else "\\x%02x" % c for c in s))
