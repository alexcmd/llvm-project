// REQUIRES: x86-registered-target
// CL-EXEC-CHARSET: inputs and intermediate files that are not sources in cl's
// source character set (seventh review, B1 and S3).

// RUN: rm -rf %t && split-file %s %t && cd %t

// LLVM bitcode is never converted from the source character set (B1), from
// the driver or from cc1, as an input or as a -save-temps step.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /clang:-emit-llvm /Foa.bc -- a.cpp
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /Foabc.obj -- a.bc
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /Foa.obj -- a.cpp
// RUN: llvm-objdump -s -j .rdata abc.obj | FileCheck --check-prefix=RDATA %s
// RUN: llvm-objdump -s -j .rdata a.obj | FileCheck --check-prefix=RDATA %s
// RDATA: 636166e9 00
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-cl-rules -fms-source-charset=windows-1252 -emit-llvm -x ir -o - a.bc | FileCheck --check-prefix=IR %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-cl-rules -fms-source-charset=windows-1252 -emit-llvm -o - a.bc | FileCheck --check-prefix=IR %s
// IR: @n = {{.*}}c"caf\E9\00"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c -### -- a.bc 2>&1 | FileCheck --check-prefix=NOSRC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /clang:-x /clang:ir -### -- a.bc 2>&1 | FileCheck --check-prefix=NOSRC %s
// NOSRC: "-cc1"
// NOSRC-NOT: -fms-source-charset
// RUN: mkdir st && cd st && %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /clang:-save-temps /Foa.obj -- ../a.cpp && cd ..
// RUN: llvm-objdump -s -j .rdata st/a.obj | FileCheck --check-prefix=RDATA %s
// The distributed ThinLTO backend: a bitcode .obj.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /O2 /clang:-flto=thin /Fothin.obj -- a.cpp
// RUN: llvm-lto -thinlto -o idx thin.obj
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /O2 /clang:-fthinlto-index=idx.thinlto.bc /clang:-x /clang:ir /Fonative.obj -- thin.obj
// RUN: llvm-objdump -s -j .rdata native.obj | FileCheck --check-prefix=RDATA %s

// Offload: the bitcode steps of -save-temps (device and host) and unbundled
// bitcode inputs (device and host).
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /clang:-nogpulib /clang:-nogpuinc /clang:--offload-arch=gfx906 /clang:-save-temps -### -- o.hip 2>&1 | grep -e '"-x" "ir"' > hipst.txt
// RUN: FileCheck --check-prefix=OFF --implicit-check-not=-fms-source-charset %s < hipst.txt
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /clang:--hip-link /clang:--no-offload-new-driver /clang:-fgpu-rdc /clang:-nogpulib /clang:--offload-arch=gfx906 -### -- a.bc 2>&1 | grep -e '"-x" "ir"' > hipbc.txt
// RUN: FileCheck --check-prefix=OFF --implicit-check-not=-fms-source-charset %s < hipbc.txt
// OFF-DAG: "-triple" "amdgcn-amd-amdhsa"
// OFF-DAG: "-triple" "x86_64-pc-windows-msvc
// The sources of those compiles are read in the source character set.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /clang:-nogpulib /clang:-nogpuinc /clang:--offload-arch=gfx906 -### -- o.hip 2>&1 | grep -e '"-x" "hip"' | FileCheck --check-prefix=OFFSRC %s
// OFFSRC: "-triple" "amdgcn-amd-amdhsa"
// OFFSRC-SAME: "-fms-source-charset=windows-1252"
// OFFSRC: "-triple" "x86_64-pc-windows-msvc
// OFFSRC-SAME: "-fms-source-charset=windows-1252"

// A preprocessing step compiled by a later step of the driver writes UTF-8
// with a byte order mark (S3): the literals are those of the one-step compile
// for every pair of character sets.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /clang:-save-temps -### -- a.cpp 2>&1 | FileCheck --check-prefix=STEPS %s
// STEPS: "-E" {{.*}}"-fms-source-charset=windows-1252" "-fms-utf8-preprocessed-output"
// STEPS: "-emit-llvm-bc"
// The cl rules apply to the second step, as to any preprocessed input.
// STEPS-SAME: "-fms-cl-rules"
// STEPS-SAME: "-fms-source-charset=windows-1252"
// STEPS-NOT: "-fms-utf8-preprocessed-output"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /clang:-save-temps /utf-8 -### -- a.cpp 2>&1 | FileCheck --check-prefix=NOFLAG %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c -### -- a.cpp 2>&1 | FileCheck --check-prefix=NOFLAG %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /E -### -- a.cpp 2>&1 | FileCheck --check-prefix=NOFLAG %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /E /clang:-save-temps -### -- a.cpp 2>&1 | FileCheck --check-prefix=NOFLAG %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /P -### -- a.cpp 2>&1 | FileCheck --check-prefix=NOFLAG %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /EP -### -- a.cpp 2>&1 | FileCheck --check-prefix=NOFLAG %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c -### -- s.S 2>&1 | FileCheck --check-prefix=NOFLAG %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /clang:-save-temps -### -- s.S 2>&1 | FileCheck --check-prefix=NOFLAG %s
// NOFLAG-NOT: "-fms-utf8-preprocessed-output"

// RUN: mkdir u && cd u && %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /clang:-S /clang:-emit-llvm /source-charset:utf-8 /Fou1.ll -- ../u.cpp && %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /clang:-S /clang:-emit-llvm /source-charset:utf-8 /clang:-save-temps /Fou2.ll -- ../u.cpp && cd ..
// RUN: FileCheck --check-prefix=U %s < u/u1.ll
// RUN: FileCheck --check-prefix=U %s < u/u2.ll
// U: @n = {{.*}}c"\E9?\00"
// U: @u8 = {{.*}}c"\C3\A9\D0\96\00"
// U: @w = {{.*}}[i16 233, i16 1046, i16 0]
// RUN: mkdir e && cd e && %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /clang:-S /clang:-emit-llvm /execution-charset:utf-8 /Foe1.ll -- ../e.cpp && %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /clang:-S /clang:-emit-llvm /execution-charset:utf-8 /clang:-save-temps /Foe2.ll -- ../e.cpp && cd ..
// RUN: FileCheck --check-prefix=E8 %s < e/e1.ll
// RUN: FileCheck --check-prefix=E8 %s < e/e2.ll
// E8: @n = {{.*}}c"\C3\A9\00"
// E8: @w = {{.*}}[i16 233, i16 0]
// The execution character set lacks the character: kept in L"" and u8"".
// RUN: mkdir c && cd c && %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /clang:-S /clang:-emit-llvm /execution-charset:.1251 /Foc1.ll -- ../e.cpp && %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /clang:-S /clang:-emit-llvm /execution-charset:.1251 /clang:-save-temps /Foc2.ll -- ../e.cpp && cd ..
// RUN: FileCheck --check-prefix=C1251 %s < c/c1.ll
// RUN: FileCheck --check-prefix=C1251 %s < c/c2.ll
// C1251: @n = {{.*}}c"?\00"
// C1251: @w = {{.*}}[i16 233, i16 0]
// A byte that is no UTF-8 in a /source-charset:utf-8 source stays.
// RUN: mkdir b && cd b && %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /clang:-S /clang:-emit-llvm /source-charset:utf-8 /clang:-Wno-invalid-source-encoding /Fob1.ll -- ../cm.cpp && %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /clang:-S /clang:-emit-llvm /source-charset:utf-8 /clang:-save-temps /Fob2.ll -- ../cm.cpp && cd ..
// The file written: a byte order mark and UTF-8. A later compile of it by
// hand reads it the same way.
// RUN: %python -c "d = open('e/e.ii', 'rb').read(); assert d.startswith(bytes.fromhex('efbbbf23')) and bytes.fromhex('22c3a922') in d"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /clang:-S /clang:-emit-llvm /execution-charset:utf-8 /Foe3.ll /TP -- e/e.ii
// RUN: FileCheck --check-prefix=E8 %s < e3.ll

// /E and /P output stays in the execution character set without a byte order
// mark, as cl, and compiles to the same literals.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /E -- e.cpp > e.i
// RUN: %python -c "d = open('e.i', 'rb').read(); assert d.startswith(b'#line 1 ') and bytes.fromhex('22e922') in d"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /P /Fip.i -- e.cpp
// RUN: %python -c "d = open('p.i', 'rb').read(); assert d.startswith(b'#line 1 ') and bytes.fromhex('22e922') in d"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /c /TP /clang:-S /clang:-emit-llvm /Foe4.ll -- e.i
// RUN: FileCheck --check-prefix=E1252 %s < e4.ll
// E1252: @n = {{.*}}c"\E9\00"
// E1252: @w = {{.*}}[i16 233, i16 0]

//--- a.cpp
extern "C" const char n[] = "café";
//--- u.cpp
extern "C" const char n[] = "Ã©Ð–";
extern "C" const char u8[] = u8"Ã©Ð–";
extern "C" const wchar_t w[] = L"Ã©Ð–";
//--- e.cpp
extern "C" const char n[] = "é";
extern "C" const wchar_t w[] = L"é";
//--- cm.cpp
/* é */ int cm;
//--- o.hip
int x;
//--- s.S
        .text
