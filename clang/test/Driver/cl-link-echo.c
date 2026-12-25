// REQUIRES: lld, system-windows
//
// CL-LINK-ECHO: without /nologo cl gives the linker its arguments in a response
// file, one on a line, and the linker prints them after its logo (14.51,
// observed). lit sets LINK=/nologo; these runs clear it.

// RUN: rm -rf %t && mkdir %t && cd %t && cp %s a.c

// RUN: env LINK= %clang_cl --target=x86_64-pc-windows-msvc -fuse-ld=lld "/Fea b.exe" a.c /link /entry:f /subsystem:console /nodefaultlib 2>%t/err \
// RUN:   | FileCheck %s --check-prefix=ECHO
// RUN: FileCheck %s --check-prefix=LOGO --input-file=%t/err
// LOGO: clang-cl openrt version
// ECHO:      {{^}}a.c
// ECHO:      lld-link openrt version
// ECHO:      Copyright (C)
// ECHO:      {{^}}"-out:a b.exe" {{$}}
// ECHO:      {{^}}/entry:f {{$}}
// ECHO-NEXT: {{^}}/subsystem:console {{$}}
// ECHO-NEXT: {{^}}/nodefaultlib {{$}}
// ECHO:      {{^}}{{.*}}a.obj {{$}}

// RUN: env LINK= %clang_cl --target=x86_64-pc-windows-msvc -fuse-ld=lld /nologo a.c /link /entry:f /subsystem:console /nodefaultlib 2>&1 \
// RUN:   | FileCheck %s --check-prefix=QUIET
// A /nologo after /link silences both programs.
// RUN: env LINK= %clang_cl --target=x86_64-pc-windows-msvc -fuse-ld=lld a.c /link /nologo /entry:f /subsystem:console /nodefaultlib 2>&1 \
// RUN:   | FileCheck %s --check-prefix=QUIET
// QUIET:     {{^}}a.c{{$}}
// QUIET-NOT: {{.}}

int f(void) { return 0; }
