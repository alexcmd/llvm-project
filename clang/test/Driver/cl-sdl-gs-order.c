// Note: %s must be preceded by --, otherwise it may be interpreted as a
// command-line option, e.g. on Mac where %s is commonly under /Users.

// openrt I-51 G3: cl 14.51 (x86 and x64, observed through @feat.00: 0x100 /GS,
// 0x200 /sdl on top of 0x80010090) turns /GS on with /sdl; a later /GS- turns
// both off, /sdl- only the /sdl part.

// RUN: %clang_cl --target=i686-pc-windows-msvc /c /sdl /GS- -### -- %s 2>&1 | FileCheck --check-prefix=NONE %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /sdl /GS- -### -- %s 2>&1 | FileCheck --check-prefix=NONE %s
// NONE-NOT: "-stack-protector"
// NONE: "-fms-feat00=2147549328"

// RUN: %clang_cl --target=i686-pc-windows-msvc /c /GS- /sdl -### -- %s 2>&1 | FileCheck --check-prefix=BOTH %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GS- /sdl -### -- %s 2>&1 | FileCheck --check-prefix=BOTH %s
// BOTH: "-stack-protector" "2"
// BOTH: "-fms-feat00=2147550096"

// RUN: %clang_cl --target=i686-pc-windows-msvc /c /sdl /GS- /GS -### -- %s 2>&1 | FileCheck --check-prefix=GS %s
// RUN: %clang_cl --target=i686-pc-windows-msvc /c /sdl /sdl- -### -- %s 2>&1 | FileCheck --check-prefix=GS %s
// GS: "-stack-protector" "2"
// GS: "-fms-feat00=2147549584"
