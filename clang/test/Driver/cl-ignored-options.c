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
// FORSCOPE-NOT: -fms-old-for-scope
// /Zc:forScope-: the for-init variable stays visible after the loop.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /TP /Zc:forScope- -### -- %s 2>&1 | FileCheck --check-prefix=FORSCOPEOLD %s
// FORSCOPEOLD: "-fms-old-for-scope" "-disable-lifetime-markers"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Zc:forScope- -### -- %s 2>&1 | FileCheck --check-prefix=FORSCOPEC %s
// FORSCOPEC: D9035
// FORSCOPEC-NOT: -fms-old-for-scope

// /clr: pure and safe are deprecated, noAssembly too (use /LN); other words
// are unknown and the option is ignored. All known ones are errors as well
// (CL-NO-CLR, cl-clr.cpp).
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /TP /clr:pure -### -- %s 2>&1 | FileCheck --check-prefix=CLRPURE %s
// CLRPURE: warning D9035 : option 'clr:pure' has been deprecated
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /TP /clr:safe -### -- %s 2>&1 | FileCheck --check-prefix=CLRSAFE %s
// CLRSAFE: warning D9035 : option 'clr:safe' has been deprecated
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /TP /clr:noAssembly /LN -### -- %s 2>&1 | FileCheck --check-prefix=CLRNOASM %s
// CLRNOASM: warning D9035 : option 'clr:noassembly' has been deprecated
// CLRNOASM: warning D9036 : write 'LN', not 'clr:noassembly'
// CLRNOASM: warning D9007 : '/LN' requires '/clr, /clr:pure or /clr:safe'; option ignored
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /TP /clr:nostdlib /clr:initialAppDomain /clr:nostdimport /clr- -### -- %s 2>&1 | FileCheck --check-prefix=CLROK %s
// CLROK-NOT: D9002
// CLROK-NOT: is not supported
// CLROK: "-cc1"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /TP /clr:oldSyntax /EHs -### -- %s 2>&1 | FileCheck --check-prefix=CLRUNK %s
// CLRUNK: warning D9002 : skipping unrecognized option '/clr:oldSyntax'
// CLRUNK-NOT: D8016
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /TP /clr: -### -- %s 2>&1 | FileCheck --check-prefix=CLREMPTY %s
// CLREMPTY: warning D9002 : skipping unrecognized option '/clr:'

// V13 (cl 14.51, observed, x86/x64/ARM64): /ZI with /clr, /clr:netcore or
// /clr:noAssembly (named in lower case) is D8016, in command-line order;
// /clr- is not. /ZI with /O1, /O2 or /Ox is silent.
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /TP /ZI /clr -### -- %s 2>&1 | FileCheck --check-prefix=ZICLR %s
// ZICLR: error D8016 : '/ZI' and '/clr' command-line options are incompatible
// RUN: not %clang_cl --target=i686-pc-windows-msvc /c /TP /clr:netcore /ZI -### -- %s 2>&1 | FileCheck --check-prefix=ZICLRNC %s
// ZICLRNC: error D8016 : '/clr:netcore' and '/ZI' command-line options are incompatible
// RUN: not %clang_cl --target=aarch64-pc-windows-msvc /c /TP /ZI /clr:noAssembly -### -- %s 2>&1 | FileCheck --check-prefix=ZICLRNA %s
// ZICLRNA: error D8016 : '/ZI' and '/clr:noassembly' command-line options are incompatible
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /TP /ZI /clr- -### -- %s 2>&1 | FileCheck --check-prefix=ZINOCLR %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /ZI /O2 -### -- %s 2>&1 | FileCheck --check-prefix=ZINOCLR %s
// RUN: %clang_cl --target=i686-pc-windows-msvc /c /ZI /Ox -### -- %s 2>&1 | FileCheck --check-prefix=ZINOCLR %s
// ZINOCLR-NOT: D8016
// ZINOCLR-NOT: warning D
// ZINOCLR: "-cc1"

// /LN needs /clr (D9007 once); with /clr:netcore it is D8016.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /LN /LN -### -- %s 2>&1 | FileCheck --check-prefix=LN %s
// LN: warning D9007 : '/LN' requires '/clr, /clr:pure or /clr:safe'; option ignored
// LN-NOT: D9007
// LN-NOT: argument unused
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /TP /LN /clr -### -- %s 2>&1 | FileCheck --check-prefix=LNCLR %s
// LNCLR-NOT: D9007
// LNCLR: error: '/clr' is not supported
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
// SILENT-NOT: -fcoroutines
// /await:strict: standard coroutines before C++20, with __cpp_impl_coroutine.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /TP /std:c++14 /await:strict -### -- %s 2>&1 | FileCheck --check-prefix=AWAITCO %s
// AWAITCO: "-fcoroutines"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /TP /std:c++14 /await:strict /EP -DAWAIT_MACRO -- %s | FileCheck --check-prefix=AWAITMACRO %s
// AWAITMACRO: impl_coroutine=201902L
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /TP /std:c++14 /EP -DAWAIT_MACRO -- %s | FileCheck --check-prefix=NOAWAITMACRO %s
// NOAWAITMACRO: impl_coroutine=__cpp_impl_coroutine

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

// /dynamicdeopt: x64 only, with /Zi or /Z7; with /ZI D8016. With /Zi or /Z7
// a second compile at -O0 writes <stem>.alt<ext>, the source named once.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /dynamicdeopt -### -- %s 2>&1 | FileCheck --check-prefix=DD %s
// DD: warning D9007 : '/dynamicdeopt' requires '/Zi or /Z7'; option ignored
// DD-NOT: argument unused
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /O2 /dynamicdeopt /Zi -### -- %s 2>&1 | FileCheck --check-prefix=DDZI %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /O2 /Z7 /dynamicdeopt -### -- %s 2>&1 | FileCheck --check-prefix=DDZI %s
// DDZI-NOT: warning D
// DDZI-NOT: "-fms-dynamic-deopt-no-inline"
// DDZI: "-cc1"{{.*}} "-O3"{{.*}} "-o" "cl-ignored-options.obj"
// DDZI: "-cc1"{{.*}} "-O0"{{.*}} "-o" "cl-ignored-options.alt.obj"{{.*}} "-fms-dynamic-deopt=cl-ignored-options.obj"{{.*}} "-fms-dynamic-deopt-alt" "-mcmodel=large"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /O2 /dynamicdeopt /Zi /Fofoo.o -### -- %s 2>&1 | FileCheck --check-prefix=DDFO %s
// DDFO: "-o" "foo.o"
// DDFO: "-o" "foo.alt.o"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /O2 /dynamicdeopt -### -- %s 2>&1 | FileCheck --check-prefix=DDNOALT %s
// DDNOALT-NOT: .alt.obj
// Without inlining the object has no .pmd_optdep.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /dynamicdeopt /Zi -### -- %s 2>&1 | FileCheck --check-prefix=DDNOINL %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /O2 /Od /dynamicdeopt /Zi -### -- %s 2>&1 | FileCheck --check-prefix=DDNOINL %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Ob0 /O2 /dynamicdeopt /Zi -### -- %s 2>&1 | FileCheck --check-prefix=DDNOINL %s
// DDNOINL: "-fms-dynamic-deopt-no-inline"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Ob1 /dynamicdeopt /Zi -### -- %s 2>&1 | FileCheck --check-prefix=DDINL %s
// DDINL-NOT: "-fms-dynamic-deopt-no-inline"
// With /FA the listing has its twin too (a.alt.asm), assembled into a.alt.obj.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /O2 /dynamicdeopt /Zi /FA -### -- %s 2>&1 | FileCheck --check-prefix=DDFA %s
// DDFA: "-cc1"{{.*}} "-O3"{{.*}} "-o" "cl-ignored-options.asm"
// DDFA: "-cc1"{{.*}} "-O0"{{.*}} "-o" "cl-ignored-options.alt.asm"
// DDFA: "-cc1as"{{.*}} "-o" "cl-ignored-options.obj"{{.*}} "cl-ignored-options.asm"
// DDFA: "-cc1as"{{.*}} "-o" "cl-ignored-options.alt.obj"{{.*}} "cl-ignored-options.alt.asm"
// The link gets /dynamicdeopt, as from cl; the linker links the twins.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /O2 /dynamicdeopt /Zi -fuse-ld=lld -### -- %s 2>&1 | FileCheck --check-prefix=DDLINK %s
// DDLINK: "-cc1"{{.*}} "-fms-dynamic-deopt=[[OBJ:[^"]*]].obj"
// DDLINK-NOT: -fms-dynamic-deopt-alt
// DDLINK: "-cc1"{{.*}} "-fms-dynamic-deopt=[[OBJ]].obj"{{.*}} "-fms-dynamic-deopt-alt"
// DDLINK: lld-link{{.*}}" "-out:cl-ignored-options.exe"{{.*}} "-dynamicdeopt"
// DDLINK-NOT: .alt.exe
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /O2 /Zi -fuse-ld=lld -### -- %s 2>&1 | FileCheck --check-prefix=DDNOLINK %s
// DDNOLINK-NOT: dynamicdeopt
// @feat.00 bits as cl 14.51 (0x80010090, 0x100 /GS, 0x200 /sdl, 0x80000
// /dynamicdeopt, the twin without 0x100).
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### -- %s 2>&1 | FileCheck --check-prefix=FEAT %s
// FEAT: "-fms-feat00=2147549584"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GS- -### -- %s 2>&1 | FileCheck --check-prefix=FEATNOGS %s
// FEATNOGS: "-fms-feat00=2147549328"
// RUN: %clang_cl --target=i686-pc-windows-msvc /c /sdl -### -- %s 2>&1 | FileCheck --check-prefix=FEATSDL %s
// FEATSDL: "-fms-feat00=2147550096"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /dynamicdeopt /Zi -### -- %s 2>&1 | FileCheck --check-prefix=FEATDD %s
// FEATDD: "-fms-feat00=2148073872"
// FEATDD: "-fms-feat00=2148073616"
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
// EXTW-NOT: -fms-external-templates-off
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /TP /external:W0 /external:templates- -### -- %s 2>&1 | FileCheck --check-prefix=EXTTEMPL %s
// EXTTEMPL: "-fms-external-templates-off"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /TP /external:templates- -### -- %s 2>&1 | FileCheck --check-prefix=EXTTEMPLNOW %s
// EXTTEMPLNOW: D9007
// EXTTEMPLNOW-NOT: -fms-external-templates-off

// /external:W5 and above (also W05, W10): D9014 and level 1.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /WX /external:W05 /external:W10 /external:W9 -### -- %s 2>&1 | FileCheck --check-prefix=EXTW5 %s
// EXTW5: warning D9014 : invalid value '5' for '/external:W'; assuming '1'
// EXTW5: warning D9014 : invalid value '10' for '/external:W'; assuming '1'
// EXTW5: warning D9014 : invalid value '9' for '/external:W'; assuming '1'
// EXTW5-NOT: argument unused
// EXTW5: "-fms-external-warning-level=1"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /external:W7 /external:W0 -### -- %s 2>&1 | FileCheck --check-prefix=EXTW7W0 %s
// EXTW7W0: D9014
// EXTW7W0-NOT: -fms-external-warning-level
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /external:W7 /external:templates- -### -- %s 2>&1 | FileCheck --check-prefix=EXTW7T %s
// EXTW7T-NOT: D9007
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

// cl reports the options it does not know after its other command-line
// messages, in command-line order, also /options and /O letters it does not
// know; /Wp64 comes in its place.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /QIfist /Ge /Wp64 /Od- /foo /kernel- /GZ -### -- %s 2>&1 | FileCheck --check-prefix=ORDER %s
// ORDER: warning D9035 : option 'Ge'
// ORDER-NEXT: warning D9002 : skipping unrecognized option 'Wp64'
// ORDER-NEXT: warning D9035 : option 'GZ'
// ORDER-NEXT: warning D9036 : write 'RTC1', not 'GZ'
// ORDER-NEXT: warning D9002 : skipping unrecognized option '/QIfist'
// ORDER-NEXT: warning D9002 : skipping unrecognized option '/O-'
// ORDER-NEXT: warning D9002 : skipping unrecognized option '/foo'
// ORDER-NEXT: warning D9002 : skipping unrecognized option '/kernel-'

// D9025 also between the letters of one /O option.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Odx /O1d /Ost /Ob1b2 /O2x -### -- %s 2>&1 | FileCheck --check-prefix=OSAME %s
// OSAME: warning D9025 : overriding '/Od' with '/Ox'
// OSAME-NEXT: warning D9025 : overriding '/Ox' with '/O1'
// OSAME-NEXT: warning D9025 : overriding '/O1' with '/Od'
// OSAME-NEXT: warning D9025 : overriding '/Os' with '/Ot'
// OSAME-NEXT: warning D9025 : overriding '/Ob1' with '/Ob2'
// OSAME-NEXT: warning D9025 : overriding '/Od' with '/O2'
// OSAME-NOT: D9025
// The /O levels are a set (cl 14.51): /O2 and /Ox stay together, /Od
// replaces each of them, in the order x, 2, 1, g; /Og replaces nothing.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /O2x /Oxd -### -- %s 2>&1 | FileCheck --check-prefix=OSET1 %s
// OSET1: warning D9025 : overriding '/Ox' with '/Od'
// OSET1-NEXT: warning D9025 : overriding '/O2' with '/Od'
// OSET1-NOT: D9025
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /O2 /Og /Od /Og /O1 -### -- %s 2>&1 | FileCheck --check-prefix=OSET2 %s
// OSET2: warning D9025 : overriding '/O2' with '/Od'
// OSET2-NEXT: warning D9025 : overriding '/Og' with '/Od'
// OSET2-NEXT: warning D9025 : overriding '/Od' with '/O1'
// OSET2-NOT: D9025
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /O1 /Ox /O1 /O2 /Ox -### -- %s 2>&1 | FileCheck --check-prefix=OSET3 %s
// OSET3: warning D9025 : overriding '/O1' with '/Ox'
// OSET3-NEXT: warning D9025 : overriding '/Ox' with '/O1'
// OSET3-NEXT: warning D9025 : overriding '/O1' with '/O2'
// OSET3-NOT: D9025

// /sourcelink<file>, /sourcelink <file>: the file must open (C1068); for
// /sourcelink:<file> the name has the ':'.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /sourcelink%s -### -- %s 2>&1 | FileCheck --check-prefix=SLOK %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /sourcelink %s -### -- %s 2>&1 | FileCheck --check-prefix=SLOK %s
// SLOK-NOT: C1068
// SLOK-NOT: argument unused
// SLOK: "-cc1"{{.*}} "-fms-sourcelink={{.*}}cl-ignored-options.c"
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /sourcelink:sl.json -### -- %s 2>&1 | FileCheck --check-prefix=SLCOLON %s
// SLCOLON: cl-ignored-options.c: fatal error C1068: cannot open file ':sl.json'
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /sourcelink%s /sourcelinknofile.json -### -- %s 2>&1 | FileCheck --check-prefix=SLLAST %s
// SLLAST: C1068: cannot open file 'nofile.json'

// 'extern constexpr' has external linkage when the last of /permissive (off),
// /permissive-, /std:c++20 and later and /Zc:externConstexpr turned it on.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /TP -### -- %s 2>&1 | FileCheck --check-prefix=ECINT %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /TP /Zc:externConstexpr /std:c++20 /permissive -### -- %s 2>&1 | FileCheck --check-prefix=ECINT %s
// ECINT: "-fms-internal-extern-constexpr"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### -- %s 2>&1 | FileCheck --check-prefix=ECEXT %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /TP /Zc:externConstexpr -### -- %s 2>&1 | FileCheck --check-prefix=ECEXT %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /TP /permissive- /std:c++14 -### -- %s 2>&1 | FileCheck --check-prefix=ECEXT %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /TP /permissive /std:c++20 -### -- %s 2>&1 | FileCheck --check-prefix=ECEXT %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /TP /permissive /std:c++latest -### -- %s 2>&1 | FileCheck --check-prefix=ECEXT %s
// ECEXT-NOT: "-fms-internal-extern-constexpr"

// /guard:signret[-]: guardcfw.h on x86 and x64 (C1083 as bare /guard), silent
// on ARM64.
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /guard:signret -I%S -### -- %s 2>&1 | FileCheck --check-prefix=SIGNRET %s
// RUN: not %clang_cl --target=i686-pc-windows-msvc /c /guard:signret- -I%S -### -- %s 2>&1 | FileCheck --check-prefix=SIGNRET %s
// SIGNRET: fatal error C1083: include file 'guardcfw.h' was not found
// SIGNRET-NOT: invalid value
// RUN: %clang_cl --target=aarch64-pc-windows-msvc /c /guard:signret -### -- %s 2>&1 | FileCheck --check-prefix=SIGNRETA64 %s
// SIGNRETA64-NOT: error
// SIGNRETA64-NOT: argument unused
// SIGNRETA64: "-cc1"{{.*}} "-msign-return-address=non-leaf" "-msign-return-address-key=b_key"
// The last one wins; /guard:signret- and the default sign nothing.
// RUN: %clang_cl --target=aarch64-pc-windows-msvc /c /guard:signret /guard:signret- -### -- %s 2>&1 | FileCheck --check-prefix=SIGNRETOFF %s
// RUN: %clang_cl --target=aarch64-pc-windows-msvc /c -### -- %s 2>&1 | FileCheck --check-prefix=SIGNRETOFF %s
// SIGNRETOFF-NOT: -msign-return-address

// /vlen=: other values than 256 and 512 are D8021, none is D8004.
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /vlen=128 -### -- %s 2>&1 | FileCheck --check-prefix=VLEN128 %s
// VLEN128: error D8021 : '/vlen=128'
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /vlen= -### -- %s 2>&1 | FileCheck --check-prefix=VLENEMPTY %s
// VLENEMPTY: error D8004 : '/vlen=' requires an argument

#ifdef AWAIT_MACRO
impl_coroutine=__cpp_impl_coroutine
#else
void f(void) {}
#endif
