// CL-LINK-EXIT: cl exits 2 for every failed link, whatever the linker's own code
// is, and adds no line of its own (14.51, observed: LNK1120, LNK1561, LNK1181).
// link and lld-link themselves exit with the number of the message.

// REQUIRES: lld, x86-registered-target, system-windows
// RUN: rm -rf %t && mkdir %t && cd %t

// Unresolved symbol.
// RUN: %python %S/Inputs/cl-exit-code.py 2 %clang_cl --target=x86_64-pc-windows-msvc \
// RUN:   -fuse-ld=lld /nologo /Zl /Fea.exe /Foa.obj %s \
// RUN:   /link /nodefaultlib /entry:cl_entry /subsystem:console \
// RUN:   | FileCheck %s --check-prefix=UNRES
// UNRES:     cl_missing
// UNRES-NOT: linker command failed

// Missing input.
// RUN: %python %S/Inputs/cl-exit-code.py 2 %clang_cl --target=x86_64-pc-windows-msvc \
// RUN:   -fuse-ld=lld /nologo /Zl /DOK /Feb.exe /Fob.obj %s \
// RUN:   /link /nodefaultlib /entry:cl_entry /subsystem:console nosuch.lib \
// RUN:   | FileCheck %s --check-prefix=NOLIB
// NOLIB:     nosuch.lib
// NOLIB-NOT: linker command failed

// A link that succeeds.
// RUN: %python %S/Inputs/cl-exit-code.py 0 %clang_cl --target=x86_64-pc-windows-msvc \
// RUN:   -fuse-ld=lld /nologo /Zl /DOK /Fec.exe /Foc.obj %s \
// RUN:   /link /nodefaultlib /entry:cl_entry /subsystem:console

int cl_missing(void);
int cl_entry(void) {
#ifdef OK
  return 0;
#else
  return cl_missing();
#endif
}
