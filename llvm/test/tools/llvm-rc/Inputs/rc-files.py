# Writes the files of rc-preprocess.test and rc-binary-files.test (they hold
# bytes that are no text, and their line breaks matter) into the directory that
# is given: <directory>/<case>/<file>.
import os
import struct
import sys

FILES = {}


def case(name, script, **files):
    FILES[name] = {"a.rc": script}
    for file, data in files.items():
        FILES[name][file.replace("__", "/").replace("_", ".")] = data


def utf16(text):
    return b"\xff\xfe" + text.encode("utf-16-le")


ONE = b"1 RCDATA { X }\r\n"

# The headers next to the script, not the ones in %TEMP%.
case("temp", b'#include "zz.h"\r\n' + ONE, zz_h=b"#define X 1\r\n",
     tmp__zz_h=b"#define X 99\r\n")
case("tempmiss", b'#include "zz.h"\r\n' + ONE, tmp__zz_h=b"#define X 99\r\n")

# Quotes that start no string, or none over lines.
case("quote", b"#if 0\r\nit's 5\" wide\r\n#endif\r\n"
     b"#ifdef Q\r\n#error a 5\" thing\r\n#endif\r\n"
     b"#if '\"' == 34\r\n1 RCDATA { 1 }\r\n#endif // don't \"\r\n"
     b"; don't \"\r\n2 RCDATA { 2 ; it\"s\r\n, 3 }\r\n"
     b"/* don't \" */ 3 RCDATA { 4 }\r\n#if 1\r\n#endif it's \"x\r\n"
     b"4 RCDATA { 5 }\r\n")
case("inactive", b"#if 0\r\nc \\\" (\"/*\")\r\n#endif\r\n#if defined(Q e)\r\n"
     b"#endif\r\n1 RCDATA { 1 }\r\n")
# A directive in a string over lines.
case("hashstr", b'1 RCDATA { "a\r\n#define A 1\r\nb",\r\nA }\r\n')

# A backslash at the end of a line of a string.
case("splice", b'1 RCDATA { "abc\\\r\ndef" }\r\n#define S "gh\\\r\n   ij"\r\n'
     b'2 RCDATA { S, "k\\\\\r\nl" }\r\n3 RCDATA { L"a\\\r\nb" }\r\n')

# Tabs, strings over lines and carriage returns: the script, included files.
case("text", b'#include "t.h"\r\n#include "t.rc2"\r\n1 RCDATA { T, "a\tb" }\r\n'
     b'2 RCDATA { "a\r\n \t b\r\n\r\n c" }\r\n3 RCDATA { "a\rb" }\r\n',
     t_h=b'#define T "a\tb"\r\n',
     t_rc2=b'4 RCDATA { "a\tb" }\r\n5 RCDATA { "a\r\n  b\r\n\r\nc" }\r\n'
           b'6 RCDATA { "a\rb" }\r\n')

# A UTF-8 mark; UTF-16 files.
case("bom", b'\xef\xbb\xbf#include "b.h"\r\n1 RCDATA { X, "\xc3\xa9", B }\r\n',
     b_h=b'\xef\xbb\xbf#define X 7\r\n#define B L"\xc3\xa9"\r\n')
case("utf16inc", b'#include "u.h"\r\n#include "u.rc2"\r\n1 RCDATA { U }\r\n',
     u_h=utf16('#define U L"\u0439"\r\n'),
     u_rc2=utf16('2 RCDATA { L"\u20ac" }\r\n'))
case("utf16main", utf16('#include "n.h"\r\n1 RCDATA { N, L"\u0439" }\r\n'),
     n_h=b'#define N L"\xe9"\r\n')
case("utf16sur", b"\xff\xfe" + '1 RCDATA { L"a\ud83db" }\r\n'.encode(
     "utf-16-le", "surrogatepass"))

case("utf16pair", utf16('1 RCDATA { "\U0001f600" }\r\n'))

# Where "#pragma code_page" counts.
PAGE = b"#pragma code_page(1251)\r\n"
RAW = b' RCDATA { L"\xe9" }\r\n'
case("pageinc", b"8 RCDATA { 1 }\r\n" + b'#include "p.rc2"\r\n2' + RAW +
     b'#include "q.rc2"\r\n', p_rc2=PAGE + b"1" + RAW, q_rc2=b"3" + RAW)
case("pageinactive", b"8 RCDATA { 1 }\r\n#if 0\r\n" + PAGE + b"#endif\r\n1" +
     RAW + b"/*\r\n#pragma code_page(1250)\r\n*/\r\n2 RCDATA { L\"\xa5\" }\r\n")
case("pageforms", b"8 RCDATA { 1 }\r\n# pragma code_page(1251)\r\n1" + RAW +
     b"#pragma CODE_PAGE(1251)\r\n2" + RAW)

# The code page of escapes.
ESC = b'STRINGTABLE { 1 "\\xE9" }\r\n'
case("escc", ESC)
case("esclate", b"8 RCDATA { 1 }\r\n" + PAGE + ESC)
case("escfirst", PAGE + ESC)

# Double-byte code pages (a Windows host).
case("dbcomment", b"#pragma code_page(932)\r\n// \x81\x5c\r\n"
     b"1 RCDATA { 1 }\r\n")
case("dbcommentend", b"#pragma code_page(932)\r\n/* \x81*/\r\n"
     b"1 RCDATA { 1 }\r\n")
case("dbescape", b"8 RCDATA { 1 }\r\n#pragma code_page(932)\r\n"
     b'1 RCDATA { "a\\x82", "b" }\r\n2 RCDATA { "a\\202 " }\r\n'
     b'3 RCDATA { L"a\\x82" }\r\nSTRINGTABLE { 1 "a\\x82" 2 "b" }\r\n'
     b'1 MENU { MENUITEM "a\\x82", 1 }\r\n')
case("db949", b"8 RCDATA { 1 }\r\n#pragma code_page(949)\r\n1 VERSIONINFO\r\n"
     b'{ BLOCK "x" { VALUE "y", "\\251 2020 X\\256" } }\r\n')

# File names that are not ASCII.
case("names", b'#include "\xe9.h"\r\n1 RCDATA "\xe9.bin"\r\n2 RCDATA { X }\r\n')
FILES["names"]["\u00e9.h"] = b"#define X 5\r\n"
FILES["names"]["\u00e9.bin"] = b"data"

# Files next to the script and in the current directory.
case("search", b'#include <only.h>\r\n#include "only.h"\r\n1 RCDATA "d.bin"\r\n'
     b"2 RCDATA { ONLY }\r\n")
FILES["search"] = {"s/a.rc": FILES["search"]["a.rc"], "s/d.bin": b"script",
                   "d.bin": b"current", "only.h": b"#define ONLY 6\r\n"}

# "#line" ends at an empty line; names of files in messages.
case("line", b'#line 100 "x.rc"\r\n\r\n1 HTML "none"\r\n')
case("nested", b'#include "sub/n.rc2"\r\n')
FILES["nested"]["sub/n.rc2"] = b'#include "m.rc2"\r\n'
FILES["nested"]["sub/m.rc2"] = b'1 HTML "none"\r\n'

# The output of a C preprocessor.
case("markers", b'# 1 "a.rc"\r\n# 1 "a.h" 1\r\nint x;\r\n# 2 "a.rc" 2\r\n\r\n'
     b"\r\n1 RCDATA { 1 }\r\n2 HTML \"none\"\r\n")

# Macros that are not the ones of C; a line too long for rc.exe.
case("macros", b"#define A 1\r\n#define A\r\n#define F(a,b) a, b\r\n"
     b"#define V(...) __VA_ARGS__\r\n#ifdef __FILE__\r\n#error x\r\n#endif\r\n"
     b"1 RCDATA { A, F(,2) 3, V(4) }\r\n")
case("macroquote", b"#define A 1\r\n1 RCDATA { A\x92}\r\n")
case("long", b"1 RCDATA {  " + b"12345," * 1500 + b"7 }\r\n")


def bitmap(header, gap=b"", offset=None, pixels=b"\1\2\3\4"):
    if offset is None:
        offset = 14 + len(header) + len(gap)
    return (b"BM" + struct.pack("<IHHI", 0, 0, 0, offset) + header + gap +
            pixels)


def info(bits=24, size=40, used=0, compression=0, height=1):
    return struct.pack("<IiiHHIIiiII", size, 1, height, 1, bits, compression,
                       0, 0, 0, used, 0)


def icon(kind, image, size=None):
    entry = struct.pack("<BBBBHHII", 16, 16, 0, 0, 3, 4,
                        len(image) if size is None else size, 22)
    return struct.pack("<HHH", 0, kind, 1) + entry + image


IMAGE = info(bits=32, height=2) + b"\5" * 8
case("bmgap", b'1 BITMAP "f"\r\n', f=bitmap(info(), b"gap!"))
case("bmpal", b'1 BITMAP "f"\r\n',
     f=bitmap(info(bits=1), b"palette.gap!", pixels=b"\1\0\0\0"))
case("bmcore", b'1 BITMAP "f"\r\n',
     f=bitmap(struct.pack("<IHHHH", 12, 1, 1, 1, 24), b"gap"))
case("bmmasks", b'1 BITMAP "f"\r\n',
     f=bitmap(info(bits=16, compression=3), b"maskmaskmask"))
case("bmbad", b'1 BITMAP "f"\r\n', f=bitmap(info(size=16)))
case("empty", b'1 ICON "f"\r\n2 CURSOR "f"\r\n3 BITMAP "f"\r\n4 ANICURSOR "f"'
     b"\r\n5 RCDATA { 1 }\r\n", f=b"")
case("iconcut", b'1 ICON "f"\r\n', f=icon(1, IMAGE[:20], len(IMAGE)))
case("iconbad", b'1 ICON "f"\r\n', f=icon(1, info(size=41)))
case("iconpng", b'1 CURSOR "f"\r\n',
     f=icon(2, b"\x89PNG\r\n\x1a\n\0\0\0\rIHDR" + b"\0" * 30))
case("cursor", b'1 CURSOR "f"\r\n', f=icon(2, info(bits=1, height=40)))
FONT = (struct.pack("<HI", 0x200, 168) + b"c" * 130 +
        struct.pack("<II", 148, 152) + b"\0" * 4 + b"Dev\0Face\0data")
case("font", b'1 FONT "f"\r\n2 8 "f"\r\n3 RCDATA { 1 }\r\n1 FONT "f"\r\n'
     b'STRINGTABLE { 1 "a" }\r\n', f=FONT)
case("fontname", b'a FONT "f"\r\n', f=FONT)

for name, files in FILES.items():
    for file, data in files.items():
        path = os.path.join(sys.argv[1], name, file)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "wb") as f:
            f.write(data)
