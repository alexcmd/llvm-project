// CL-OPT-OVERRIDE: cl 19.44 (observed) warns D9025 when a later option of the
// same kind replaces an earlier different one, once per change in command
// line order, and D9007 for an option that has no effect without another.

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /O1 /O2 /MD /MT /MD /GR /GR- /W3 /W4 /Zi /Z7 /EHsc /EHa /std:c++17 /std:c++20 /fp:fast /fp:precise /Zp /Zp8 /permissive- /permissive /GL /GL- -### -- %s 2>&1 | FileCheck --check-prefix=OVR %s
// OVR: warning D9025 : overriding '/O1' with '/O2'
// OVR: warning D9025 : overriding '/MD' with '/MT'
// OVR: warning D9025 : overriding '/MT' with '/MD'
// OVR: warning D9025 : overriding '/GR' with '/GR-'
// OVR: warning D9025 : overriding '/W3' with '/W4'
// OVR: warning D9025 : overriding '/Zi' with '/Z7'
// OVR: warning D9025 : overriding '/EHs' with '/EHa'
// OVR: warning D9025 : overriding '/std:c++17' with '/std:c++20'
// OVR: warning D9025 : overriding '/fp:fast' with '/fp:precise'
// OVR: warning D9025 : overriding '/Zp' with '/Zp8'
// OVR: warning D9025 : overriding '/permissive-' with '/permissive'
// OVR: warning D9025 : overriding '/GL' with '/GL-'
// OVR-NOT: D9025
// OVR-NOT: D9007

// A warning also under /WX (cl: exit 0).
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /WX /O1 /O2 /EHc -### -- %s 2>&1 | FileCheck --check-prefix=WX %s
// WX: warning D9025 : overriding '/O1' with '/O2'
// WX: warning D9007 : '/EHc' requires '/EHa, /EHs or /GX'; option ignored
// WX-NOT: {{error(:| D8)}}

// More kinds: /O letters (/Ox is /O2: no warning for /O2i- after /Ox), /EH letters.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /Od /Ox /Ot /Os /O2i- /Oi /EHs- /EHsc /EHc- /W4 /Wall /W3 -### -- %s 2>&1 | FileCheck --check-prefix=OVR2 %s
// OVR2: warning D9025 : overriding '/Od' with '/Ox'
// OVR2: warning D9025 : overriding '/Ot' with '/Os'
// OVR2: warning D9025 : overriding '/Oi-' with '/Oi'
// OVR2: warning D9025 : overriding '/EHs-' with '/EHs'
// OVR2: warning D9025 : overriding '/EHc' with '/EHc-'
// OVR2: warning D9025 : overriding '/W4' with '/W3'
// OVR2-NOT: D9025

// Silent: equal options, /O2 /Ox, /O1 /Os, /Os /O2, /w /W0, /GL- /GL,
// /EHa /EHs-, /EHs /EHa-, /W4 /Wall.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /O2 /Ox /O2 /MT /MT /W4 /Wall /GL- /GL /EHa /EHs- /Zi /Zi -### -- %s 2>&1 | FileCheck --check-prefix=SILENT %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /O1 /Os /EHs /EHa- /w /W0 -### -- %s 2>&1 | FileCheck --check-prefix=SILENT %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /Os /O2 -### -- %s 2>&1 | FileCheck --check-prefix=SILENT %s
// SILENT-NOT: D9025
// SILENT-NOT: D9007

// D9007.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /EHc /Gm -### -- %s 2>&1 | FileCheck --check-prefix=REQ %s
// REQ: warning D9035 : option 'Gm' has been deprecated
// REQ: warning D9007 : '/EHc' requires '/EHa, /EHs or /GX'; option ignored
// REQ: warning D9007 : '/Gm' requires '/Zi or /ZI'; option ignored
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /EHsc /Gm /Zi -### -- %s 2>&1 | FileCheck --check-prefix=NOREQ %s
// NOREQ-NOT: D9007

// /EHc and /EHr need a positive /EHs, /EHa or a /GX anywhere on the command
// line; /EHc- needs nothing; /EHr is accepted.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /EHs-c- -### -- %s 2>&1 | FileCheck --check-prefix=EHSILENT %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /EHc- -### -- %s 2>&1 | FileCheck --check-prefix=EHSILENT %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /EHa-c- -### -- %s 2>&1 | FileCheck --check-prefix=EHSILENT %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /EHs- /EHsc /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=NOREQ %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /EHscr -### -- %s 2>&1 | FileCheck --check-prefix=EHSILENT %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /EHcs -### -- %s 2>&1 | FileCheck --check-prefix=EHSILENT %s
// EHSILENT-NOT: {{warning(:| D9)}}
// EHSILENT-NOT: {{error(:| D8)}}
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /EHs-c -### -- %s 2>&1 | FileCheck --check-prefix=REQC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /EHc /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=REQC %s
// REQC-NOT: {{warning(:| D9)}}
// REQC: warning D9007 : '/EHc' requires '/EHa, /EHs or /GX'; option ignored
// REQC-NOT: {{warning(:| D9)}}
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /EHrc -### -- %s 2>&1 | FileCheck --check-prefix=REQR %s
// REQR: warning D9007 : '/EHr' requires '/EHa, /EHs or /GX'; option ignored
// REQR: warning D9007 : '/EHc' requires '/EHa, /EHs or /GX'; option ignored
// REQR-NOT: {{error(:| D8)}}

// The letters cl does not know are named one by one, the others apply.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /EHsxyr- -### -- %s 2>&1 | FileCheck --check-prefix=EHUNK %s
// EHUNK: warning D9002 : skipping unrecognized option '/EHx'
// EHUNK: warning D9002 : skipping unrecognized option '/EHy'
// EHUNK: warning D9002 : skipping unrecognized option '/EH-'
// EHUNK: "-fcxx-exceptions"

// Replacements of /EHs, /EHa, /GX, also within one option.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /EHs-s /EHa /EHs- /EHs /GX- /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=EHOVR %s
// EHOVR: warning D9025 : overriding '/EHs-' with '/EHs'
// EHOVR: warning D9025 : overriding '/EHs' with '/EHa'
// EHOVR: warning D9025 : overriding '/EHa' with '/EHs'
// EHOVR: warning D9035 : option 'GX-' has been deprecated
// EHOVR: warning D9036 : write 'EHs-c-', not 'GX-'
// EHOVR: warning D9025 : overriding '/EHs' with '/GX-'
// EHOVR-NOT: D9025

// /GX and /GX-: D9035 and D9036 each time, no word about unused options.
// /GX- turns the model off; the '-' of the other letter (/EHa /EHs-) keeps the
// code generation and only drops _CPPUNWIND (CL-EH-MODEL, cl-eh-model.cpp).
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /WX /EHa- /GX -### -- %s 2>&1 | FileCheck --check-prefix=GX %s
// GX: warning D9035 : option 'GX' has been deprecated
// GX: warning D9036 : write 'EHsc', not 'GX'
// GX-NOT: unused during
// GX: "-fcxx-exceptions"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /EHsc /GX- -### -- %s 2>&1 | FileCheck --check-prefix=EHOFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /EHa /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=EHOFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /EHs /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=EHOFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /EHs- /GX -### -- %s 2>&1 | FileCheck --check-prefix=EHOFF %s
// EHOFF-NOT: "-fcxx-exceptions"
// EHOFF: "-fms-eh-no-unwind"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /kernel -### -- %s 2>&1 | FileCheck --check-prefix=KERNEL %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /TC -### -- %s 2>&1 | FileCheck --check-prefix=KERNEL %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /EHsc -### -- %s 2>&1 | FileCheck --check-prefix=KERNEL %s
// KERNEL-NOT: "-fms-eh-no-unwind"

// /LD without a link is silent.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /WX /LD -### -- %s 2>&1 | FileCheck --check-prefix=EHSILENT %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /LD /LDd -### -- %s 2>&1 | FileCheck --check-prefix=EHSILENT %s

// Options passed with /clang: are not cl's: -MD and -MT write a depfile, -O2,
// -Og, -w and -W4 are clang's.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /MD /W3 /O1 -clang:-MD -clang:-MTx.obj -clang:-MFx.d -clang:-w -clang:-W4 -clang:-Og -clang:-O2 -### -- %s 2>&1 | FileCheck --check-prefix=EHSILENT %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /MT /RTC1 -clang:-MD -clang:-O2 -### -- %s 2>&1 | FileCheck --check-prefix=EHSILENT %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /MD -clang:-MD /MT -### -- %s 2>&1 | FileCheck --check-prefix=CRT %s
// CRT: warning D9025 : overriding '/MD' with '/MT'
// CRT-NOT: D9025

// Not in the clang driver.
// RUN: %clang --target=x86_64-pc-windows-msvc -c -O1 -O2 -### -- %s 2>&1 | FileCheck --check-prefix=GNU %s
// GNU-NOT: D9025

// /w and /W0 silence the compiler, not the command line warnings (cl: /W4 /w
// D9025, /w /Gm D9035 and D9007).
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /W4 /w /Gm -### -- %s 2>&1 | FileCheck --check-prefix=QUIET %s
// QUIET: warning D9035 : option 'Gm' has been deprecated
// QUIET: warning D9025 : overriding '/W4' with '/w'
// QUIET: warning D9007 : '/Gm' requires '/Zi or /ZI'; option ignored

// /Og: D9035, and D9025 when it is overridden but not when it overrides.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /Og /Od -### -- %s 2>&1 | FileCheck --check-prefix=OG %s
// OG: warning D9035 : option 'Og' has been deprecated
// OG: warning D9025 : overriding '/Og' with '/Od'
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /Od /Og -### -- %s 2>&1 | FileCheck --check-prefix=OG2 %s
// OG2: warning D9035 : option 'Og' has been deprecated
// OG2-NOT: D9025

// Only the cl text: no D9025 next to the D8016 of a C and a C++ /std:, no
// "argument unused" for the overridden /TC, no complex-range note for /fp:.
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /std:c11 /std:c++17 -### -- %s 2>&1 | FileCheck --check-prefix=NOISE1 %s
// NOISE1-NOT: D9025
// NOISE1: error D8016 : '/std:c11' and '/std:c++17' command-line options are incompatible
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /TC /TP /fp:fast /fp:precise -### -- %s 2>&1 | FileCheck --check-prefix=NOISE2 %s
// NOISE2: warning D9025 : overriding '/TC' with '/TP'
// NOISE2: warning D9025 : overriding '/fp:fast' with '/fp:precise'
// NOISE2-NOT: argument unused
// NOISE2-NOT: complex range

// D9026 only when a plain input follows the /TC or /TP that follows a /Tc or
// /Tp file (cl: /Tc x.c /TP alone is silent).
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /Tc%s /TP -### 2>&1 | FileCheck --check-prefix=NO26 %s
// NO26-NOT: D9026
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /Tc%s /TP -### -- %s 2>&1 | FileCheck --check-prefix=YES26 %s
// YES26: warning D9026 : options apply to entire command line

// /O1, /O2 and /Ox include /Og: no D9025 for /Og /O2 (cl: D9035 alone).
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /Og /O2 -### -- %s 2>&1 | FileCheck --check-prefix=OG3 %s
// OG3: warning D9035 : option 'Og' has been deprecated
// OG3-NOT: D9025

// /w keeps the D9xxx warnings but silences the other driver warnings, which
// cl does not have (here "argument unused" for /Fe with /Zs).
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /w /O1 /O2 /Fe:%t.exe -### -- %s 2>&1 | FileCheck --check-prefix=QUIET2 %s
// QUIET2: warning D9025 : overriding '/O1' with '/O2'
// QUIET2-NOT: argument unused

// The program name (cl 19.51): D9035 for each /o; a /Fe is D9025 for the /Fe
// before it and each /o since, twice if there is an /o; an /o overrides in
// silence, the same name too.
// RUN: %clang_cl -### --target=x86_64-pc-windows-msvc /c /oa /Feb /oc /Fed -- %s 2>&1 | FileCheck -check-prefix=PROG %s
// PROG:      Command line warning D9035 : option 'o' has been deprecated and will be removed in a future release
// PROG-NEXT: Command line warning D9025 : overriding '/oa' with '/Feb'
// PROG-NEXT: Command line warning D9025 : overriding '/oa' with '/Feb'
// PROG-NEXT: Command line warning D9035 : option 'o'
// PROG-NEXT: Command line warning D9025 : overriding '/Feb' with '/Fed'
// PROG-NEXT: Command line warning D9025 : overriding '/oc' with '/Fed'
// PROG-NEXT: Command line warning D9025 : overriding '/Feb' with '/Fed'
// PROG-NEXT: Command line warning D9025 : overriding '/oc' with '/Fed'
// PROG-NOT:  D9025
// RUN: %clang_cl -### --target=x86_64-pc-windows-msvc /c /Fe: a.exe /Feb -- %s 2>&1 | FileCheck -check-prefix=PROGFE %s
// PROGFE:     D9025 : overriding '/Fe:a.exe' with '/Feb'
// PROGFE-NOT: D9025
// RUN: %clang_cl -### --target=x86_64-pc-windows-msvc /c /Fea /oa /Fea /ob -- %s 2>&1 | FileCheck -check-prefix=PROGSILENT %s
// PROGSILENT-NOT: D9025
