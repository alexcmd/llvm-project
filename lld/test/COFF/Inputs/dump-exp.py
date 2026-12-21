# Prints an export file (.exp) for FileCheck: machine, section names, the
# .drectve text (after its UTF-8 BOM), the export directory (base, number of
# functions and names, DLL name, name strings in file order) and the symbols
# in order ($N labels with the name they point to).
import struct
import sys

d = open(sys.argv[1], "rb").read()
mach, nsec, ts, symptr, nsym, opt, ch = struct.unpack_from("<HHIIIHH", d, 0)
strtab = d[symptr + 18 * nsym :]
secs = []
for i in range(nsec):
    o = 20 + opt + 40 * i
    name = d[o : o + 8].rstrip(b"\0").decode()
    vs, va, sz, ptr = struct.unpack_from("<IIII", d, o + 8)
    secs.append((name, d[ptr : ptr + sz]))
print("machine=0x%x sections=%s" % (mach, ",".join(n for n, _ in secs)))
for name, data in secs:
    if name == ".drectve":
        bom = data.startswith(b"\xef\xbb\xbf")
        print("drectve%s=[%s]" % (" bom" if bom else "", data[3 if bom else 0 :].decode()))
edata = secs[0][1]
base, nfun, nnames = struct.unpack_from("<III", edata, 16)
strings = edata[40 + 4 * nfun + 6 * nnames :].split(b"\0")[:-1]
print("base=%d functions=%d names=%d dll=%s" % (base, nfun, nnames, strings[0].decode()))
print("strings: " + " ".join(s.decode() for s in strings[1:]))
syms = []
i = 0
while i < nsym:
    o = symptr + 18 * i
    raw = d[o : o + 8]
    if raw[:4] == b"\0\0\0\0":
        off = struct.unpack_from("<I", raw, 4)[0]
        name = strtab[off : strtab.index(b"\0", off)].decode()
    else:
        name = raw.rstrip(b"\0").decode()
    val, sec, typ, cls, aux = struct.unpack_from("<IhHBB", d, o + 8)
    if name.startswith("$N"):
        name += ":" + edata[val : edata.index(b"\0", val)].decode()
    syms.append(name)
    i += 1 + aux
print("symbols: " + " ".join(syms))
