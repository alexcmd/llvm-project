// openrt SANCOV-FUZZER: clang-cl /fsanitize=fuzzer without ASan links in every
// C runtime (the objects name __start___sancov_cntrs and the other coverage
// section delimiters; libFuzzer has them, they used to come with the ASan
// runtime only) and the fuzzer finds the target. (In this suite for its
// clang-cl substitution; the program is not built with ASan.)
// openrt CW5: the three sanitizer hooks libFuzzer then cannot find are not reported either.
// RUN: %clang_cl -fsanitize=fuzzer -MT %s %Fe%t-mt
// RUN: not %run %t-mt -seed=1 -runs=10000000 2>&1 | FileCheck %s
// RUN: %clang_cl -fsanitize=fuzzer -MD %s %Fe%t-md
// RUN: not %run %t-md -seed=1 -runs=10000000 2>&1 | FileCheck %s
// CHECK-NOT: Failed to find function
// CHECK-NOT: no interesting inputs were found
// CHECK: BINGO
// CHECK: ERROR: libFuzzer

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n) {
  if (n > 2 && d[0] == 'H' && d[1] == 'i' && d[2] == '!') {
    fprintf(stderr, "BINGO\n");
    fflush(stderr);
    abort();
  }
  return 0;
}
