// openrt F244: the coverage sections of objects compiled by cl.exe are
// registered through clang_rt.cl_compat (lld-link takes it for the sancov.lib
// those objects name) when the DLL is loaded and given back, with the same
// ranges, when it is unloaded. Bool flags go through the 8-bit counter
// functions. The DLL below has the sections and symbols of such an object
// (sanitizer_win_cl_coverage.h). It is not built with ASan; it is in this
// suite for its clang-cl substitution.
// RUN: %clang_cl -fuse-ld=lld -MD -LD -DDLL %s %Fe%t.dll
// RUN: %clang_cl -fuse-ld=lld -MD %s %Fe%te.exe
// RUN: %run %te.exe %t.dll 2>&1 | FileCheck %s
// RUN: %clang_cl -fuse-ld=lld -MT -LD -DDLL %s %Fe%t-mt.dll
// RUN: %run %te.exe %t-mt.dll 2>&1 | FileCheck %s

#include <stdint.h>
#include <stdio.h>
#include <windows.h>

#ifdef DLL
#pragma comment(lib, "sancov.lib")
#ifdef _M_IX86
#pragma comment(linker, "/include:__Sancov8bitUsed")
#pragma comment(linker, "/include:__SancovBoolFlagUsed")
#pragma comment(linker, "/include:__SancovPcTableUsed")
#else
#pragma comment(linker, "/include:_Sancov8bitUsed")
#pragma comment(linker, "/include:_SancovBoolFlagUsed")
#pragma comment(linker, "/include:_SancovPcTableUsed")
#endif

#pragma section(".sancov$D", read, write)
#pragma section(".sancov$E", read, write)
#pragma section(".sancov$F", read, write)
#pragma section(".sancov$G", read, write)
#pragma section(".sancov$H", read, write)
#pragma section(".sancov$I", read, write)
#pragma section(".sancovconst$J", read)
#pragma section(".sancovconst$K", read)
#pragma section(".sancovconst$M", read)
#define IN(s) __declspec(allocate(s))
extern "C" {
IN(".sancov$D") uint64_t __sancov$8bitCountersStart = 0;
IN(".sancov$E") uint8_t Counters[3] = {0};
IN(".sancov$F") uint64_t __sancov$8bitCountersEnd = 0;
IN(".sancov$G") uint64_t __sancov$BoolFlagStart = 0;
IN(".sancov$H") uint8_t Flags[3] = {0};
IN(".sancov$I") uint64_t __sancov$BoolFlagEnd = 0;
IN(".sancovconst$J") extern const uint64_t __sancov$PCTableStart = 0;
IN(".sancovconst$K") extern const uintptr_t PCs[6] = {1, 1, 2, 0, 3, 0};
IN(".sancovconst$M") extern const uint64_t __sancov$PCTableEnd = 0;

static const char *Kind(uint8_t *b) {
  return b == Counters ? "counters" : b == Flags ? "flags" : "unknown";
}
void __sanitizer_cov_8bit_counters_init(uint8_t *b, uint8_t *e) {
  fprintf(stderr, "init %s %d\n", Kind(b), (int)(e - b));
}
void __sanitizer_cov_8bit_counters_cleanup(uint8_t *b, uint8_t *e) {
  fprintf(stderr, "cleanup %s %d\n", Kind(b), (int)(e - b));
}
void __sanitizer_cov_pcs_init(const uintptr_t *b, const uintptr_t *e) {
  fprintf(stderr, "init pcs %d %d\n", b == PCs, (int)(e - b));
}
void __sanitizer_cov_pcs_cleanup(const uintptr_t *b, const uintptr_t *e) {
  fprintf(stderr, "cleanup pcs %d %d\n", b == PCs, (int)(e - b));
}
}
#else
int main(int argc, char **argv) {
  for (int i = 0; i < 2; ++i) {
    HMODULE dll = LoadLibraryA(argv[1]);
    fprintf(stderr, "loaded %d\n", dll != nullptr);
    FreeLibrary(dll);
    fprintf(stderr, "unloaded\n");
  }
}
#endif

// CHECK-DAG: init counters 3
// CHECK-DAG: init flags 3
// CHECK-DAG: init pcs 1 6
// CHECK: loaded 1
// CHECK-DAG: cleanup counters 3
// CHECK-DAG: cleanup flags 3
// CHECK-DAG: cleanup pcs 1 6
// CHECK: unloaded
// CHECK: loaded 1
// CHECK-DAG: cleanup counters 3
// CHECK-DAG: cleanup flags 3
// CHECK-DAG: cleanup pcs 1 6
// CHECK: unloaded
