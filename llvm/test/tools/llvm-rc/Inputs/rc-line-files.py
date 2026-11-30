# Writes the files of rc-preprocess-lines.test to a directory.
import os
import struct
import sys

ROOT = sys.argv[1]


def write(name, text, newline="\r\n"):
    path = os.path.join(ROOT, name)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(text.replace("\n", newline).encode("latin-1"))


# Two backslashes at the end of a line in inactive text.
PAIR = r"""#if 0
foo \\
#endif
1 RCDATA { 1 }
#if 0
C:\dir\\
#else
2 RCDATA { 2 }
#endif
#ifdef X
// In a comment it is a splice: C:\dir\\
#endif
#endif
3 RCDATA { 3 }
#ifdef X
"C:\dir\\
#endif
4 RCDATA { 4 }
#ifdef X
#define A \\\\
#endif
5 RCDATA { 5 }
#if 1
#else
'\\
#endif
6 RCDATA { 6 }
"""
write("pair/a.rc", PAIR)
write("pair/b.rc", PAIR, "\n")
write("pair/c.rc", '#include "c.rc2"\n')
write("pair/c.rc2", PAIR)

# The same in directives and arguments: a backslash and a splice.
JOIN = r"""#define U \\
2 RCDATA { 2 }
1 RCDATA { 1 }
#define S(x) #x
3 RCDATA { S(5 \\
6) }
#define V "a\\
b"
4 RCDATA { V }
#if 1 \
 || (0)
5 RCDATA { 5 }
#endif
"""
write("join/a.rc", JOIN)
write("join/b.rc", JOIN, "\n")
write("join/c.rc", '#include "c.rc2"\n')
write("join/c.rc2", JOIN)

# Long names.
N31 = "abcdefghijklmnopqrstuvwxyz_1234"
N32 = N31 + "5"
write(
    "names/a.rc",
    f"""#define {N32} 1
#if defined({N32})
1 RCDATA {{ 1 }}
#endif
#ifdef {N32}
2 RCDATA {{ {N32} }}
#endif
#define {N31} 7
#if defined({N31}x) && defined {N32} && {N32}y == 7
3 RCDATA {{ {N31} }}
#endif
#define M {N32}
#define D(x) defined(x)
#if M == 7
4 RCDATA {{ 4 }}
#elif 0 || \\
  {N32}
5 RCDATA {{ 5 }}
#endif
#define F({N32}) {N31}
6 RCDATA {{ F(6) }}
#define H({N32}) #{N31}
7 RCDATA {{ H(7) }}
#define {"n" * 254} 8
8 RCDATA {{ {"n" * 254} }}
#define {"n" * 255} 9
#ifdef {"n" * 255}
9 RCDATA {{ 9 }}
#endif
#define K(x) <x.h>
#include K({N32})
#ifdef INCLUDED
10 RCDATA {{ 10 }}
#endif
""",
)
write("names/7.h", "#define INCLUDED\n")
write("names/b.rc", f"#define F({N32}) {N32}\n1 RCDATA {{ F(5) }}\n")
write("names/c.rc", f"#define F({N31}) {N31}\n1 RCDATA {{ F(5) }}\n")

# "0X".
write(
    "hex/a.rc",
    """#define S(x) #x
#define T(x) S(x)
#define V 0X1A
1 RCDATA { S(0X10) T(0X10) T(V) T(0XABL), 0X10 }
""",
)

# Comments made with "##", and at the end of a macro.
write(
    "made/a.rc",
    """#define SLASH(s) /##s
#define COMMENT SLASH(/)
#define OPEN SLASH(*)
#define I(x) x
#define SL /
#define STR(x) #x
1 RCDATA { 1 } COMMENT 2 RCDATA { 2 }
3 OPEN x
*/ RCDATA { 3 }
4 RCDATA { 4 } SL/ }
5 RCDATA { I(COMMENT) , "
5 }
#if 1 COMMENT + ( "
6 RCDATA { 6 }
#endif
""",
)

# Macros that are used in macros and in arguments.
write(
    "nested/a.rc",
    """#define CAT(a, b) a##b
#define I(x) x
#define STR_(x) #x
#define STR(x) STR_(x)
#define ABC CAT(CAT(a, b), c)
#define SELF(x) x##_ SELF
#define ONE(x) 1##x
#define NAME NAME + 1
#define LP (
#define CALL CAT LP a, b)
#define CD 7
#define F(x) x + 1
1 RCDATA { STR(CAT(CAT(a, b), c)) }
2 RCDATA { STR(ABC) STR(I(CAT(CAT(a, b), c))) }
3 RCDATA { STR(CAT(C, D)) STR(CAT(F, (2))) STR(CAT(CD + CD, CD)) }
4 RCDATA { STR(ONE(F(2))) STR(CAT(1, F)(2)) STR(CALL) }
5 RCDATA { I(STR_(ABC) STR(NAMED)) }
#define U CAT(CAT(CAT(1, 2), 3), 4)
#define V CAT(CAT(1, 2), 3)
#if V == 123
6 RCDATA { V }
#endif
7 RCDATA { I(CAT(CAT(1, 2), 3)), I(I(CAT(CAT(4, 5), 6))) }
""",
)

# Operands of #if and #line.
write(
    "operand/a.rc",
    """#if 10000000000 == 1410065408
1 RCDATA { 1 }
#endif
#if a->b
2 RCDATA { 2 }
#endif
#if 1 += 1
3 RCDATA { 3 }
#endif
#if 0 <<= 1
4 RCDATA { 4 }
#endif
#line 0x10 "x.rc"
5 RCDATA { 5 }
#line 'a'
6 RCDATA { 6 }
""",
)
write("operand/b.rc", "#if 99999999999\n#endif\n1 RCDATA { zz }\n")
write("operand/c.rc", "#line +5\n#line 1L\n#line 99999999999\n#line 5 x\n")
write("operand/d.rc", "#if 1 \\x\n#endif\n#define A(...,x) x\n")
write("operand/e.rc", '#line 0x1F "q.rc"\n1 RCDATA { zz }\n')

# Carriage returns and spaces in arguments.
write("cr/a.rc", '#include "a.rc2"\n')
write(
    "cr/a.rc2",
    "#define S(x) #x\n1 RCDATA { S(a\rb) }\n#define\rQ 2\n2 RCDATA { Q }\n"
    '3 RCDATA { "a\rb" }\n4 RCDATA { S(5 \\ \n x) }\n/\r/ zz\n/\r* zz */\n'
    "5 RCDATA { S(1\\\n2) }\n",
)

# Options.
write("opt/a.rc", "1 RCDATA { X }\n")
write("opt/b.rc", "1 RCDATA { 1 }\n")
write("opt/r.rsp", '/nologo\n\t/dX="5 6" /fo r.res\na.rc')
write("opt/nested.rsp", "@r.rsp")
write("opt/empty.rc", "#ifdef A\n1 RCDATA { A 1 }\n#endif\n2 RCDATA { 2 }\n")
write("opt/u8.rc", "#pragma code_page(1252)\n1 RCDATA { 1 }\n")
write("opt/u8if.rc", "#if 0\n#pragma code_page(1252)\n#endif\n1 RCDATA { 1 }\n")

# An image that is none.
write("image/a.rc", '1 RCDATA "none"\n1 BITMAP "f"\n2 RCDATA { zz }\n')
write("image/f", "xx" + "\0" * 60)

# Bitmap headers: the colors of the palette are 1 << (planes * bits).
def bitmap(planes, bits, compression=0):
    header = struct.pack("<IiiHHIIiiII", 40, 1, 1, planes, bits, compression, 0, 0, 0, 0, 0)
    return (struct.pack("<2sIHHI", b"BM", 0, 0, 0, 54) + header + b"data").decode("latin-1")


write("bitmap/a.rc", '1 BITMAP "a"\n2 BITMAP "b"\n3 BITMAP "c"\n')
write("bitmap/b.rc", '1 BITMAP "d"\n')
write("bitmap/a", bitmap(0, 24), "\n")
write("bitmap/b", bitmap(1, 0), "\n")
write("bitmap/c", bitmap(2, 4), "\n")
write("bitmap/d", bitmap(1, 24, 3), "\n")

# Marks in front of lines of a header.
write("mark/a.rc", '#pragma code_page(65001)\n#include "a.rc2"\n')
write("mark/a.rc2", "\xef\xbb\xbf\xef\xbb\xbf#define X 1\n\xef\xbb\xbf1 RCDATA { X }\n")

# Hard links.
write("link/a.rc", '#include "a.h"\n1 RCDATA "data"\n')
write("link/a.h", "#define X 1\n")
write("link/data", "data")
for name in ("a.rc", "a.h", "data"):
    os.link(os.path.join(ROOT, "link", name), os.path.join(ROOT, "link", name + ".lnk"))
write("link/other", "other")
os.link(os.path.join(ROOT, "link/other"), os.path.join(ROOT, "link/other.lnk"))

# Macros that double.
double = "#define A0()\n" + "".join(
    f"#define A{i}() A{i - 1}()A{i - 1}()\n" for i in range(1, 60)
)
write("cost/empty.rc", double + "A59()\n1 RCDATA { 1 }\n")
write("cost/if.rc", double + "#if A59() 1\n#endif\n1 RCDATA { 1 }\n")
write(
    "cost/text.rc",
    "#define B0 1,\n"
    + "".join(f"#define B{i} B{i - 1} B{i - 1}\n" for i in range(1, 60))
    + "1 RCDATA { B59 1 }\n",
)
write("cost/deep.rc", "#define f(x) x\n1 RCDATA { " + "f(" * 900 + "1" + ")" * 900 + " }\n")
write("cost/deep60.rc", "#define f(x) x\n1 RCDATA { " + "f(" * 60 + "1" + ")" * 60 + " }\n")
write(
    "cost/arg.rc",
    "#define f(x) x x\n1 RCDATA { " + "f(" * 50 + "1," + ")" * 50 + " 1 }\n",
)

for n in (32, 33):
    write(f"cost/if{n}.rc", "#if 1\n" * n + "#endif\n" * n + "1 RCDATA { 1 }\n")

# windres.
write("windres/a.rc", r'STRINGTABLE { 1 "C:\dir\" 2 L"x\" }' + "\n", "\n")
write(
    "windres/b.rc",
    '1 VERSIONINFO { BLOCK "StringFileInfo" { BLOCK "040904b0" { VALUE "a", } } }\n',
    "\n",
)
