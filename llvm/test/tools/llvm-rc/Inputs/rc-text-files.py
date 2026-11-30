# Writes the files of rc-macro-text.test to a directory.
import os
import sys

ROOT = sys.argv[1]


def write(name, text):
    path = os.path.join(ROOT, name)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(text.replace("\n", "\r\n").encode("latin-1"))


MACROS = r"""#define S(x) #x
#define X(x) S(x)
#define ID(x) x
#define X2(x) ID(x)
#define X10 7
#define e 9
#define U 8
"""

# Control characters in strings in macro arguments.
write(
    "control/a.rc",
    MACROS
    + '#define C "\x02q\x03"\n'
    + '1 RCDATA { C, ID("\x02q\x03"), X2(C) }\n'
    + '2 RCDATA { ID("\x02q\x03z"), X2("\x03\x02") }\n'
)
write("control/b.rc", MACROS + '1 RCDATA { ID("a\x1ab") }\n')

# Numbers that start with ".", their suffixes, and what comes after them.
write(
    "number/a.rc",
    MACROS
    + "#define V 1.0.0Xbeta\n#define F 1\n"
    + "1 RCDATA { X(a.0X1) }\n2 RCDATA { X(1.2.0X1) }\n3 RCDATA { X(V) }\n"
    + "4 RCDATA { X(.0X10) }\n5 RCDATA { X(0X1.0X1) }\n6 RCDATA { X(.5U) }\n"
    + "7 RCDATA { X(1.5F) }\n8 RCDATA { X(5.FF) }\n9 RCDATA { X(1e5U) }\n",
)

# "@" and "`" in text that is read again, the character after a backslash.
write(
    "at/a.rc",
    MACROS
    + "#define V C:\\e\\U@x\n#define W(x) x a`b\n#define G(x) 5\n#define F(x) G(x)\n"
    + "1 RCDATA { X(foo@bar.com) }\n2 RCDATA { X(@) }\n3 RCDATA { X(V) }\n"
    + "4 RCDATA { X(W(q)) }\n5 RCDATA { F(`) }\n",
)
write("at/b.rc", MACROS + "1 RCDATA { ID(a@b) }\n")

# Very many uses of a macro without the end of the arguments.
write("open/a.rc", '#include "a.h"\n1 RCDATA { 1 }\n')
write("open/a.h", "#define f(x) x\n#define M " + "f( " * 200000 + "\n")
write("open/b.rc", '#include "a.h"\nM\n')

# Arguments whose expansion has commas or parentheses.
COMMAS = r"""#define STR(x) #x
#define XSTR(x) STR(x)
#define X3(x) XSTR(x)
#define X4(x) X3(x)
#define PSTR(x) XSTR((x))
#define TWO(a, b) #a "-" #b
#define XTWO(a, b) TWO(a, b)
#define ONE2(x) TWO(x)
#define MK(a, b) a,b
#define ID(x) x
#define ALL(...) XSTR(__VA_ARGS__)
#define CAT(a, b) a##b
#define XCAT(a, b) CAT(a, b)
#define SCAT(a, b) XSTR(XCAT(a, b))
#define NONE(x) 5
#define E
#define VER 1,2,3,4
#define VERP (1,2)
#define VERS 'a,b',c
#define VERT 1,,2,
#define VERN VER , 9
#define OPEN (1,2
#define OBJ XSTR(VER)
"""
USES = [
    "XSTR(VER)",
    "X3(VER)",
    "X4(VER)",
    "PSTR(VER)",
    "XSTR(VERP)",
    "XSTR(VERS)",
    "XSTR(VERT)",
    "XSTR(VERN)",
    "XSTR(MK(1,2))",
    "XSTR(MK(VER,5))",
    "XSTR(ID(VER))",
    "ALL(VER)",
    "SCAT(VER,5)",
    "XTWO(VER,5)",
    "XTWO(5,VER)",
    "XTWO(VER,VER)",
    "ONE2(VER)",
    "XSTR(OPEN)",
    "OBJ",
    "XSTR(DEF)",
    "XSTR(VER E)",
    "XSTR(E a E E b E)",
]
write(
    "comma/a.rc",
    COMMAS + "".join("%d RCDATA { %s }\n" % (n, u) for n, u in enumerate(USES, 1)),
)
write(
    "comma/b.rc",
    COMMAS + "1 RCDATA { NONE(TWO(1)) }\n2 RCDATA { STR(TWO(1)) }\n"
    "3 RCDATA { STR(1,TWO(2)) }\n4 RCDATA { ONE2(VER) }\n5 RCDATA { XSTR(VER) }\n",
)

# In a header: two backslashes, a line break, and an empty line.
write("empty/a.rc", '#include "a.rc2"\n9 RCDATA { 9 }\n')
write(
    "empty/a.rc2",
    MACROS
    + "#define A C:\\x\\\\\n\n1 RCDATA { 1 }\n2 RCDATA { 2 }\n"
    + "#define B 7 \\\\\n\n5\n3 RCDATA { X(B) }\n"
    + '#define Q "7\\\\\n\n8"\n4 RCDATA { Q }\n'
    + "#define R(x) x \\\\\n\n5\n5 RCDATA { R(1) }\n"
    + '6 RCDATA { "a\\\\\n\nb", ID("a\\\\\n\nb"), S(a\\\\\n\nb) }\n'
    + '#ident "a\\\\\n\nb"\n7 RCDATA { 7 }\n',
)
write("empty/b.rc", '#include "b.h"\n')
write("empty/b.h", "#define A 7 \\\\\n\n")

# The end of a header after a carriage return, or in a token.
ENDS = [
    "a\\\r",
    "a\\\\",
    "a\\\\\r",
    "a..\r",
    "..",
    " 12\r",
    "1.5\r",
    "5U\r",
    "#define A(x) x\nA(1)\r",
    "#define C 5\nC\r",
    ".",
    "*",
]
for n, text in enumerate(ENDS):
    write("ends/%d.rc" % n, '#include "%d.rc2"\n9 RCDATA { 9 }\n' % n)
    write("ends/%d.rc2" % n, text)
write("ends/ok.rc", '#include "ok.rc2"\n{ 9 }\n')
write("ends/ok.rc2", "a /\r\r")
write("ends/ok2.rc", '#include "ok2.rc2"\n{ 9 }\n')
write("ends/ok2.rc2", "abc\n&&")
