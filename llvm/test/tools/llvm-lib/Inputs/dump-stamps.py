# Prints the time stamps of an import library or an export file (.exp):
#   archive dates=<...>, members=<...> or header=<...> edata=<...>
# "now" is a stamp of the last hour, "hash" any other member stamp; the sets of
# an archive are sorted.
import struct
import sys
import time


def show(value):
    return "now" if -5 <= time.time() - value <= 3600 else "%08X" % value


data = open(sys.argv[1], "rb").read()
if data[:8] == b"!<arch>\n":
    pos, dates, members = 8, set(), set()
    while pos + 60 <= len(data):
        name = data[pos : pos + 16].decode().strip()
        date = data[pos + 16 : pos + 28].decode().strip()
        size = int(data[pos + 48 : pos + 58].decode().strip())
        body = data[pos + 60 : pos + 60 + size]
        pos += 60 + size + (size & 1)
        dates.add(date if date == "-1" else show(int(date)))
        if name in ("/", "//") or name.startswith("/<"):
            continue
        short = body[:4] == b"\0\0\xff\xff"
        stamp = show(struct.unpack_from("<I", body, 8 if short else 4)[0])
        fixed = len(sys.argv) > 2 and stamp == sys.argv[2]
        members.add(stamp if stamp == "now" or fixed else "hash")
    print("dates=%s members=%s" % (",".join(sorted(dates)), ",".join(sorted(members))))
else:
    nsec, stamp = struct.unpack_from("<HI", data, 2)
    assert data[20:26] == b".edata"
    ptr = struct.unpack_from("<I", data, 20 + 20)[0]
    edata = struct.unpack_from("<I", data, ptr + 4)[0]
    print("header=%s edata=%s" % (show(stamp), show(edata)))
