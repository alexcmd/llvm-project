// CL-HELP-BANNER / CL-BE / CL-BD / CL-BV: what cl 19.51 prints for /?, /Be,
// /Bd and /Bv (observed), with our own banner and passes.
//  - the banner (two lines, LOGO-OPENRT) is followed by an empty line; /?
//    prints it too (stderr), not with /nologo;
//  - /Be: a makefile rule on stderr (working directory, INCLUDE LIB LIBPATH
//    CL _CL_ LINK as set, the executable and its arguments as given), also
//    with /nologo and without a source (then D8003, exit 2);
//  - /Bv: "Compiler Passes:" and " <path>: Version a.b.c.d" on stderr, after
//    the banner, then D8003 (exit 2) if there is no source;
//  - /Bd: after the source name, the pass command line between ` and ', on
//    stdout; on stderr when the pass preprocesses to stdout. Tools read -D and
//    "-I <dir>" from it. The linker: its arguments one on a line, then the
//    command line. cl also has a line for its code generator, which is not a
//    process of its own here;
//  - in /Bv the versions are in one column; one line for each file we have.
// None of the three is D9002.

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Fo%t.obj -- %s 2>&1 >%t.out | FileCheck %s --check-prefix=BANNER --match-full-lines --strict-whitespace
//      BANNER:clang-cl openrt version {{[0-9]+\.[0-9]+\.[0-9]+}}{{( \([^)]+\))?}} for x64
// BANNER-NEXT:Copyright (C) LLVM Project and openrt contributors. Apache-2.0 WITH LLVM-exception.
//BANNER-EMPTY:
// BANNER-NOT:{{.+}}

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /? 2>&1 >%t.out | FileCheck %s --check-prefix=BANNER --match-full-lines --strict-whitespace
// RUN: FileCheck %s --check-prefix=HELP-OUT --input-file=%t.out
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /? 2>&1 >%t.out | count 0
// HELP-OUT-NOT: openrt version
// HELP-OUT-NOT: OVERVIEW:
// HELP-OUT: CL.EXE COMPATIBILITY OPTIONS

// RUN: env INCLUDE=incdir LIB=libdir %clang_cl --target=x86_64-pc-windows-msvc /nologo /Be /c /DFOO=1 /Fo%t.obj -- %s 2>&1 >%t.out | FileCheck %s --check-prefix=BE --match-full-lines --strict-whitespace
//      BE:all:
// BE-NEXT:	@cd {{.+}}
// BE-NEXT:	@set INCLUDE=incdir
// BE-NEXT:	@set LIB=libdir
// BE-NEXT:	@set LIBPATH={{.*}}
// BE-NEXT:	@set CL={{.*}}
// BE-NEXT:	@set _CL_={{.*}}
// BE-NEXT:	@set LINK={{.*}}
// BE-NEXT:	{{.*clang[^ ]*}} --target=x86_64-pc-windows-msvc /nologo /Be /c /DFOO=1 /Fo{{.+}} -- {{.*}}cl-compiler-info.c
//  BE-NOT:{{.+}}

// A response file is "@<<", its text follows; the options of CL are not
// repeated (cl 19.51).
// RUN: printf '/c\n/DRSP=1' > %t.rsp
// RUN: env CL=/DFROMCL=1 %clang_cl --target=x86_64-pc-windows-msvc /nologo /Be @%t.rsp /Fo%t.obj -- %s 2>&1 >%t.out | FileCheck %s --check-prefix=BE-RSP --match-full-lines --strict-whitespace
//       BE-RSP:	@set CL=/DFROMCL=1
//       BE-RSP:	@set LINK={{.*}}
//  BE-RSP-NEXT:	{{.*clang[^ ]*}} --target=x86_64-pc-windows-msvc /nologo /Be @<< /Fo{{.+}} -- {{.*}}cl-compiler-info.c
//  BE-RSP-NEXT:/c
//  BE-RSP-NEXT:/DRSP=1<<
// BE-RSP-EMPTY:
//   BE-RSP-NOT:{{.+}}

// Without /nologo the rule follows the banner; without a source D8003 follows it.
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /Be 2>&1 | FileCheck %s --check-prefix=BE-NOSRC
// BE-NOSRC: clang-cl openrt version
// BE-NOSRC-NEXT: Copyright (C) LLVM Project and openrt contributors.
// BE-NOSRC-EMPTY:
// BE-NOSRC-NEXT: all:
// BE-NOSRC-NEXT: @cd
// BE-NOSRC: @set LINK=
// BE-NOSRC-NEXT: {{clang[^ ]*}} --target=x86_64-pc-windows-msvc /Be{{$}}
// BE-NOSRC-NEXT: error D8003 : missing source filename
// BE-NOSRC-NOT: D9002

// RUN: not %clang_cl --target=x86_64-pc-windows-msvc -fms-compatibility-version=19.51.36260 /Bv 2>&1 | FileCheck %s --check-prefix=BV
// BV: clang-cl openrt version {{.+}} for x64
// BV-NEXT: Copyright (C) LLVM Project and openrt contributors.
// BV-EMPTY:
// BV-NEXT: Compiler Passes:
// BV-NEXT: {{^ [^ ].*clang[^ ]*:  +Version 19\.51\.36260\.0$}}
// BV-NOT:  Version 19
// BV:      error D8003 : missing source filename
// BV-NOT: D9002

// The columns of cl; the linker, if there is one next to the driver, with its
// own version.
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc -fms-compatibility-version=19.51.36260 /nologo /Bv 2>%t.bv
// RUN: %python %S/Inputs/cl-bv.py %t.bv

// /Be before /Bv, whatever the order on the command line.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Bv /Be /c /Fo%t.obj -- %s 2>&1 >%t.out | FileCheck %s --check-prefix=BE-BV
// BE-BV: all:
// BE-BV: @set LINK=
// BE-BV-NEXT: /nologo /Bv /Be /c
// BE-BV-NEXT: Compiler Passes:
// BE-BV-NEXT: Version
// BE-BV-NOT: D9002

// RUN: %clang_cl --target=x86_64-pc-windows-msvc -fms-compatibility-version=19.51.36260 /nologo /Bd /c /external:I extdir /DFOO=1 /UBAR /Iuser /imsvc sysdir /Fo%t.obj -- %s 2>%t.err | FileCheck %s --check-prefix=BD
// /Bd is claimed: no unused-argument warning (D9007 for /external:I without
// /external:W is printed by cl as well).
// RUN: FileCheck %s --check-prefix=BD-ERR < %t.err
// BD-ERR-NOT: argument unused
// BD: {{^}}cl-compiler-info.c{{$}}
// BD-NEXT: {{^`.*clang[^ ]*}} -cc1 -D_MSC_VER=1951 -D_MSC_FULL_VER=195136260 -D_MSC_BUILD=0 -D_M_AMD64=100 -D_M_X64=100 -D_WIN64 -D_WIN32 -triple x86_64-pc-windows-msvc{{[^ ]*}} {{.*}} -I extdir -DFOO=1 -UBAR -I user {{.*}}-I sysdir {{.*}}'{{$}}
// BD-NOT: {{^`}}

// The job's own spelling is not printed: no separate -D value, no -isystem.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Bd /c /external:I extdir /DFOO=1 /UBAR /imsvc sysdir /Fo%t.obj -- %s | FileCheck %s --check-prefix=BD-SPELL
// BD-SPELL: {{^`}}
// BD-SPELL-NOT: {{ -D FOO=1| -U BAR|isystem}}

// x86: no x64 macros.
// RUN: %clang_cl --target=i686-pc-windows-msvc -fms-compatibility-version=19.51.36260 /nologo /Bd /c /Fo%t.obj -- %s | FileCheck %s --check-prefix=BD-X86
// BD-X86: -cc1 -D_MSC_VER=1951 -D_MSC_FULL_VER=195136260 -D_MSC_BUILD=0 -D_WIN32 -triple i686-pc-windows-msvc

// The linker.
// RUN: mkdir -p %t.dir && cd %t.dir && cp %s a.c
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc -fuse-ld=%t.dir/no-such-link.exe /nologo /Bd /Foa.obj /Fea.exe a.c /link /entry:cl_compiler_info /nodefaultlib 2>/dev/null | FileCheck %s --check-prefix=BD-LINK
// BD-LINK:      {{^`.*}} -cc1 {{.*'$}}
// BD-LINK-NEXT: {{^-out:a.exe$}}
// BD-LINK:      {{^-nologo$}}
// BD-LINK:      {{^/entry:cl_compiler_info$}}
// BD-LINK-NEXT: {{^/nodefaultlib$}}
// BD-LINK-NEXT: {{^a.obj$}}
// BD-LINK-NEXT: {{^`".*no-such-link.exe" (@.+|-out:a.exe .* a.obj)'$}}

// Preprocessing to stdout: the name and the pass line go to stderr.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Bd /E -- %s 2>%t.err | FileCheck %s --check-prefix=BD-E-OUT
// RUN: FileCheck %s --check-prefix=BD-E-ERR --input-file=%t.err
// BD-E-OUT-NOT: {{^`}}
// BD-E-OUT: int cl_compiler_info(void)
// BD-E-ERR: {{^}}cl-compiler-info.c{{$}}
// BD-E-ERR-NEXT: {{^`.*clang[^ ]*}} -cc1 -D_MSC_VER={{.*}} -E {{.*}}'{{$}}

// Nothing with -###, and not for the clang driver.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Be /Bd /Bv /c -### -- %s 2>&1 | FileCheck %s --check-prefix=HASH
// HASH-NOT: all:
// HASH-NOT: Compiler Passes:
// HASH-NOT: {{^`}}

int cl_compiler_info(void) { return 0; }
