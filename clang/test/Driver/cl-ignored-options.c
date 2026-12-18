// B13: options that cl 14.51 calls deprecated, ignores or does not know
// (observed with the x64, x86 and ARM64 cl): its warning, whether compilation
// goes on, and no effect. Codes as cl; the wording of D9002 and D9036 is the
// project's.

// /hotpatch is x86 only.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /hotpatch -### -- %s 2>&1 | FileCheck --check-prefix=HOTPATCH64 %s
// HOTPATCH64: warning D9002 : skipping unrecognized option '/hotpatch'
// HOTPATCH64-NOT: "-fms-hotpatch"
// RUN: %clang_cl --target=i686-pc-windows-msvc /c /hotpatch /arch:AVX2 -### -- %s 2>&1 | FileCheck --check-prefix=HOTPATCH32 %s
// HOTPATCH32-NOT: D9002
// HOTPATCH32: "-fms-hotpatch"
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /options:strict /hotpatch -### -- %s 2>&1 | FileCheck --check-prefix=HOTSTRICT %s
// HOTSTRICT: error D8043 : option '/hotpatch' is not recognized under strict option checking

// D9035, D9036 (each occurrence, a warning also under /WX).
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /WX /Ge /GZ /Ge -### -- %s 2>&1 | FileCheck --check-prefix=GE %s
// GE: warning D9035 : option 'Ge' has been deprecated and will be removed in a future release
// GE: warning D9035 : option 'GZ' has been deprecated and will be removed in a future release
// GE: warning D9036 : write 'RTC1', not 'GZ'
// GE: warning D9035 : option 'Ge' has been deprecated and will be removed in a future release
// GE-NOT: argument unused

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Zc:forScope- /Zc:forScope -### -- %s 2>&1 | FileCheck --check-prefix=FORSCOPE %s
// FORSCOPE: warning D9035 : option 'Zc:forScope-' has been deprecated and will be removed in a future release
// FORSCOPE: warning D9025 : overriding '/Zc:forScope-' with '/Zc:forScope'
// FORSCOPE-NOT: argument unused

// /clr: pure and safe are deprecated, noAssembly too (use /LN); other words
// are unknown and the option is ignored.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /TP /clr:pure -### -- %s 2>&1 | FileCheck --check-prefix=CLRPURE %s
// CLRPURE: warning D9035 : option 'clr:pure' has been deprecated
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /TP /clr:safe -### -- %s 2>&1 | FileCheck --check-prefix=CLRSAFE %s
// CLRSAFE: warning D9035 : option 'clr:safe' has been deprecated
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /TP /clr:noAssembly /LN -### -- %s 2>&1 | FileCheck --check-prefix=CLRNOASM %s
// CLRNOASM: warning D9035 : option 'clr:noassembly' has been deprecated
// CLRNOASM: warning D9036 : write 'LN', not 'clr:noassembly'
// CLRNOASM: warning D9007 : '/LN' requires '/clr, /clr:pure or /clr:safe'; option ignored
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /TP /clr:nostdlib /clr:initialAppDomain /clr:nostdimport /clr- -### -- %s 2>&1 | FileCheck --check-prefix=CLROK %s
// CLROK-NOT: warning D
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /TP /clr:oldSyntax /EHs -### -- %s 2>&1 | FileCheck --check-prefix=CLRUNK %s
// CLRUNK: warning D9002 : skipping unrecognized option '/clr:oldSyntax'
// CLRUNK-NOT: D8016
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /TP /clr: -### -- %s 2>&1 | FileCheck --check-prefix=CLREMPTY %s
// CLREMPTY: warning D9002 : skipping unrecognized option '/clr:'

// /LN needs /clr (D9007 once); with /clr:netcore it is D8016.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /LN /LN -### -- %s 2>&1 | FileCheck --check-prefix=LN %s
// LN: warning D9007 : '/LN' requires '/clr, /clr:pure or /clr:safe'; option ignored
// LN-NOT: D9007
// LN-NOT: argument unused
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /TP /LN /clr -### -- %s 2>&1 | FileCheck --check-prefix=LNCLR %s
// LNCLR-NOT: D9007
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /TP /LN /clr:netcore -### -- %s 2>&1 | FileCheck --check-prefix=LNNETCORE %s
// LNNETCORE-NOT: D9007
// LNNETCORE: error D8016 : '/LN' and '/clr:netcore' command-line options are incompatible

// /await: D9047 (two lines); with /await:strict D8016. /await:strict alone is
// silent, also under /WX.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /await -### -- %s 2>&1 | FileCheck --check-prefix=AWAIT %s
// AWAIT: warning D9047 : option 'await' has been deprecated and will be removed in a future release.
// AWAIT-NEXT: Standard C++ coroutines are available by default in C++20 or later, or use '/await:strict' in earlier language modes.
// AWAIT-NOT: argument unused
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /await /await:strict -### -- %s 2>&1 | FileCheck --check-prefix=AWAITSTRICT %s
// AWAITSTRICT: warning D9047 : option 'await'
// AWAITSTRICT: error D8016 : '/await' and '/await:strict' command-line options are incompatible
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /WX /await:strict /Zc:externConstexpr -### -- %s 2>&1 | FileCheck --check-prefix=SILENT %s
// SILENT-NOT: argument unused

// Unknown to cl: D9002, D8043 under /options:strict. /Wp64 is named without
// the slash and stays a warning under /options:strict.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /QIfist /kernel- /Zc:externConstexpr- /external:templates /dynamicdeopt:foo /Wp64 -### -- %s 2>&1 | FileCheck --check-prefix=UNK %s
// UNK-DAG: warning D9002 : skipping unrecognized option '/QIfist'
// UNK-DAG: warning D9002 : skipping unrecognized option '/kernel-'
// UNK-DAG: warning D9002 : skipping unrecognized option '/Zc:externConstexpr-'
// UNK-DAG: warning D9002 : skipping unrecognized option '/external:templates'
// UNK-DAG: warning D9002 : skipping unrecognized option '/dynamicdeopt:foo'
// UNK-DAG: warning D9002 : skipping unrecognized option 'Wp64'
// UNK-NOT: argument unused
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /options:strict /QIfist /Wp64 -### -- %s 2>&1 | FileCheck --check-prefix=UNKSTRICT %s
// UNKSTRICT-DAG: warning D9002 : skipping unrecognized option 'Wp64'
// UNKSTRICT-DAG: error D8043 : option '/QIfist' is not recognized under strict option checking
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /kernel /kernel- -### -- %s 2>&1 | FileCheck --check-prefix=KERNEL %s
// KERNEL: warning D9002 : skipping unrecognized option '/kernel-'
// KERNEL: "-fno-rtti"

// /Qimprecise_fwaits and /Qsafe_fp_loads: x86 only; on x86 the first needs
// /fpexcept (D9007, also with /fp:except), the second is silent.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Qimprecise_fwaits /Qsafe_fp_loads -### -- %s 2>&1 | FileCheck --check-prefix=Q64 %s
// Q64: warning D9002 : skipping unrecognized option '/Qimprecise_fwaits'
// Q64: warning D9002 : skipping unrecognized option '/Qsafe_fp_loads'
// RUN: %clang_cl --target=i686-pc-windows-msvc /c /Qimprecise_fwaits /fp:except /Qsafe_fp_loads -### -- %s 2>&1 | FileCheck --check-prefix=Q32 %s
// Q32: warning D9007 : '/Qimprecise_fwaits' requires '/fpexcept'; option ignored
// Q32-NOT: D9002
// Q32-NOT: argument unused

// /dynamicdeopt: x64 only, with /Zi or /Z7 (no .alt.obj here,
// CLANG-CL-GAP(b13)); with /ZI D8016.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /dynamicdeopt -### -- %s 2>&1 | FileCheck --check-prefix=DD %s
// DD: warning D9007 : '/dynamicdeopt' requires '/Zi or /Z7'; option ignored
// DD-NOT: argument unused
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /dynamicdeopt /Zi -### -- %s 2>&1 | FileCheck --check-prefix=DDZI %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Z7 /dynamicdeopt -### -- %s 2>&1 | FileCheck --check-prefix=DDZI %s
// DDZI-NOT: warning D
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /dynamicdeopt /ZI -### -- %s 2>&1 | FileCheck --check-prefix=DDZIE %s
// DDZIE: error D8016 : '/dynamicdeopt' and '/ZI' command-line options are incompatible
// RUN: %clang_cl --target=i686-pc-windows-msvc /c /dynamicdeopt /Zi -### -- %s 2>&1 | FileCheck --check-prefix=DD32 %s
// DD32: warning D9002 : skipping unrecognized option '/dynamicdeopt'

// /O letters cl does not know: D9002 '/O<letter>', the others apply.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /O2 /Od- -### -- %s 2>&1 | FileCheck --check-prefix=ODMINUS %s
// ODMINUS: warning D9025 : overriding '/O2' with '/Od'
// ODMINUS: warning D9002 : skipping unrecognized option '/O-'
// ODMINUS: "-O0"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /TP /Oz /Ob /Ob4 /Op- /O2p -### -- %s 2>&1 | FileCheck --check-prefix=OLETTERS %s
// OLETTERS: warning D9002 : skipping unrecognized option '/Oz'
// OLETTERS: warning D9002 : skipping unrecognized option '/Ob'
// OLETTERS: warning D9002 : skipping unrecognized option '/Ob4'
// OLETTERS: warning D9002 : skipping unrecognized option '/Op-'
// OLETTERS: warning D9002 : skipping unrecognized option '/Op'
// OLETTERS-NOT: argument unused
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /O2sy- /Oi- /Og /Ob2 -### -- %s 2>&1 | FileCheck --check-prefix=OKNOWN %s
// OKNOWN-NOT: D9002
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /options:strict /Od- -### -- %s 2>&1 | FileCheck --check-prefix=OSTRICT %s
// OSTRICT: error D8043 : option '/O-' is not recognized under strict option checking

// /external: D9007 without /external:W<n> (the /external:env: directories are
// still searched); D8021 for /external:W<text>.
// RUN: env FOO=%S %clang_cl --target=x86_64-pc-windows-msvc /c /external:templates- /external:env:FOO -### -- %s 2>&1 | FileCheck --check-prefix=EXT %s
// EXT: warning D9007 : '/external:templates-' requires '/external:W'; option ignored
// EXT: warning D9007 : '/external:env:' requires '/external:W'; option ignored
// EXT-NOT: argument unused
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /external:templates- /external:W3 -### -- %s 2>&1 | FileCheck --check-prefix=EXTW %s
// EXTW-NOT: D9007
// EXTW-NOT: argument unused
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /external:Wall -### -- %s 2>&1 | FileCheck --check-prefix=EXTWALL %s
// EXTWALL: error D8021 : '/external:Wall'

// /pathmap: needs /experimental:deterministic.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /pathmap:a=b /pathmap:c=d -### -- %s 2>&1 | FileCheck --check-prefix=PATHMAP %s
// PATHMAP: warning D9007 : '/pathmap:' requires '/experimental:deterministic'; option ignored
// PATHMAP: warning D9007 : '/pathmap:' requires '/experimental:deterministic'; option ignored
// PATHMAP-NOT: -fdebug-prefix-map
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /experimental:deterministic /pathmap:a=b -### -- %s 2>&1 | FileCheck --check-prefix=PATHMAPDET %s
// PATHMAPDET-NOT: D9007
// PATHMAPDET: -fdebug-prefix-map=a=b

// clang-cl options cl does not know: D9002 and no effect, unless
// -fms-clang-identity.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /TP /showIncludes:user /showFilenames /showFilenames- /Zc:dllexportInlines- /Zc:dllexportInlines /Zc:twoPhase -### -- %s 2>&1 | FileCheck --check-prefix=CLANGONLY %s
// CLANGONLY-DAG: warning D9002 : skipping unrecognized option '/showIncludes:user'
// CLANGONLY-DAG: warning D9002 : skipping unrecognized option '/showFilenames'
// CLANGONLY-DAG: warning D9002 : skipping unrecognized option '/showFilenames-'
// CLANGONLY-DAG: warning D9002 : skipping unrecognized option '/Zc:dllexportInlines-'
// CLANGONLY-DAG: warning D9002 : skipping unrecognized option '/Zc:dllexportInlines'
// CLANGONLY-DAG: warning D9002 : skipping unrecognized option '/Zc:twoPhase'
// CLANGONLY: "-cc1"
// CLANGONLY-NOT: --show-includes
// CLANGONLY-NOT: -fno-dllexport-inlines
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /TP /Zc:twoPhase -### -- %s 2>&1 | FileCheck --check-prefix=TWOPHASE %s
// TWOPHASE: "-fdelayed-template-parsing"
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /options:strict /Zc:twoPhase -### -- %s 2>&1 | FileCheck --check-prefix=ONLYSTRICT %s
// ONLYSTRICT: error D8043 : option '/Zc:twoPhase' is not recognized under strict option checking
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /TP -fms-clang-identity /showIncludes:user /Zc:dllexportInlines- -### -- %s 2>&1 | FileCheck --check-prefix=IDENTITY %s
// IDENTITY-NOT: D9002
// IDENTITY: "--show-includes"
// IDENTITY: "-fno-dllexport-inlines"

// /vlen=: other values than 256 and 512 are D8021, none is D8004.
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /vlen=128 -### -- %s 2>&1 | FileCheck --check-prefix=VLEN128 %s
// VLEN128: error D8021 : '/vlen=128'
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /vlen= -### -- %s 2>&1 | FileCheck --check-prefix=VLENEMPTY %s
// VLENEMPTY: error D8004 : '/vlen=' requires an argument

void f(void) {}
