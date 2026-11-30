# Writes the files of rc-parens.test to a directory.
import os
import sys

ROOT = sys.argv[1]


def write(name, text):
    with open(os.path.join(ROOT, name), "wb") as f:
        f.write(text.replace("\n", "\r\n").encode("latin-1"))


os.makedirs(ROOT, exist_ok=True)
# Controls: what is around the title. It is skipped, and a number is only one.
TITLES = [
    '("ab")',
    '(("ab"))',
    '("ab"',
    '"ab"))',
    '(L"ab")',
    ',,("ab")',
    '(\n"ab"\n)',
    '("ab)")',
    "(7)",
    "7)",
    "(-7)",
]
DIALOG = "".join(
    "%d DIALOGEX 0,0,1,1 { LTEXT %s,5,6,7,8,9 CONTROL %s,5,0,1,6,7,8,9 }\n" % (n, t, t)
    for n, t in enumerate(TITLES, 1)
)
# The title 100 and the ID 5; the title "ab" and the ID 5.
DIALOG += "20 DIALOGEX 0,0,1,1 { LTEXT (100+5),6,7,8,9 }\n"
DIALOG += '21 DIALOGEX 0,0,1,1 { LTEXT "ab"+5,6,7,8,9 }\n'
write("dialog.rc", DIALOG)
write(
    "string.rc",
    """STRINGTABLE { 1 ("a") 2 (("b")) 3 ("c" 4 "d") 5 ("e" "f") 6 ("g") "h"
  7, ("i") 8 (,"j") 9 "k" (10) "l" 11 (L"m"
  ) 12 "n" ) "o" }
""",
)
write(
    "menuex.rc",
    """1 MENUEX { MENUITEM ("a"), 1 MENUITEM (("b")),2 MENUITEM ("c", 3 MENUITEM "d"), 4
  MENUITEM ("e") POPUP ("f"), 6 { MENUITEM (L"g") } }
""",
)
# Others do not take it.
OTHERS = [
    '1 DIALOG 0,0,1,1 CAPTION ("ab") { }',
    '1 DIALOG 0,0,1,1 CLASS ("ab") { }',
    '1 DIALOG 0,0,1,1 FONT 8,("ab") { }',
    '1 DIALOG 0,0,1,1 { CONTROL "ab",1,("BUTTON"),1,1,1,1,1 }',
    '1 MENU { MENUITEM ("ab"), 1 }',
    '1 MENU { POPUP ("ab") { MENUITEM "a", 1 } }',
    '1 ACCELERATORS { ("a"), 1 }',
    '1 RCDATA { ("ab") }',
    '1 RCDATA ("ab")',
    '1 DLGINCLUDE ("ab")',
    '1 VERSIONINFO { BLOCK ("ab") { VALUE "a", "b" } }',
    '1 VERSIONINFO { BLOCK "a" { VALUE ("a"), "b" } }',
    '1 VERSIONINFO { BLOCK "a" { VALUE "a", ("b") } }',
]
for n, text in enumerate(OTHERS):
    write("no%d.rc" % n, text + "\n")

# Other numbers and strings: closing parentheses and signs.
write(
    "number.rc",
    """1 DIALOGEX 1,2),(3,+4,5) STYLE ,1 EXSTYLE +2 CAPTION )"c") CLASS "k") FONT +8,"a"),(4,(0,1)
{ LTEXT "a",)5,+6,7),(8,9+1),+1,+2,3) EDITTEXT +7,,1,2,3,(4 }
2 MENU { MENUITEM "a"),,,)5,) POPUP )"b") { MENUITEM "c",+(6 } }
3 MENUEX { MENUITEM "a",+5,)6 }
4 ACCELERATORS { "a"),)5,ALT )"b",6 }
STRINGTABLE { )5 "x" }
1 VERSIONINFO FILEVERSION )1,)2 { BLOCK )"k") { VALUE "v"),)5,"w"),6,) } }
5 TOOLBAR +5,6) { BUTTON )7 }
""",
)

# An error in parentheses comes before the next token is read.
write("order1.rc", '1 RCDATA { ("ab") }\n')
write("order2.rc", "1 RCDATA { ((59)<<16 | 2) }\n")
# No long numbers in versions.
for n, text in enumerate(["1,2,3L,4", "1L", "1,(1+2L)", "1,2,3,0x4l"]):
    write("ver%d.rc" % n, "1 VERSIONINFO FILEVERSION %s {}\n" % text)
write("ok.rc", "1 VERSIONINFO FILEVERSION 1,2,3,4 FILEOS 4L {}\n")
# A cursor that is none ends the run.
write("cursor.rc", '1 ANICURSOR "x.cur"\n2 RCDATA { zz }\n')
write("x.cur", "text")
