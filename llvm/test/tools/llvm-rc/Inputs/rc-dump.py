# Prints the resources of .res files, one on a line: type, name, memory flags,
# language and data.
import struct
import sys


def name(data, pos):
    if data[pos : pos + 2] == b"\xff\xff":
        return str(struct.unpack_from("<H", data, pos + 2)[0]), pos + 4
    end = pos
    while data[end : end + 2] != b"\0\0":
        end += 2
    return data[pos:end].decode("utf-16-le"), end + 2


for file in sys.argv[1:]:
    with open(file, "rb") as f:
        data = f.read()
    pos = 32
    while pos < len(data):
        size, header = struct.unpack_from("<II", data, pos)
        kind, at = name(data, pos + 8)
        title, at = name(data, at)
        flags, language = struct.unpack_from("<HH", data, pos + header - 12)
        body = data[pos + header : pos + header + size]
        print(
            "%s %s %x %x: %s" % (kind, title, flags, language, body.hex())
            if size <= 400
            else "%s %s %x %x: (%d)" % (kind, title, flags, language, size)
        )
        pos = (pos + header + size + 3) & ~3
