// openrt ASAN-MDD-FREED: with the debug C runtime DLL (/MDd) a block that was freed is still ASan's: the debug-heap functions answer for it with the ASan report of /MTd and never hand it to the debug heap, which reads its own header before the pointer (ucrtbased assertions and an access violation were the result).
// RUN: %clang_cl_asan %Od -MDd %s %Fe%t
// RUN: not %run %t 0 2>&1 | FileCheck --check-prefix=FREE %s
// RUN: not %run %t 1 2>&1 | FileCheck --check-prefix=FREE %s
// RUN: not %run %t 2 2>&1 | FileCheck --check-prefix=FREE %s
// RUN: not %run %t 3 2>&1 | FileCheck --check-prefix=FREE %s
// RUN: not %run %t 4 2>&1 | FileCheck --check-prefix=MSIZE %s
// RUN: %run %t 5 2>&1 | FileCheck --check-prefix=ALIVE %s
// FREE-NOT: Assertion failed
// FREE-NOT: access-violation
// FREE-NOT: Damage before
// FREE: AddressSanitizer: attempting double-free
// MSIZE-NOT: Assertion failed
// MSIZE-NOT: access-violation
// MSIZE: attempting to call malloc_usable_size() for pointer which is not owned
// ALIVE-NOT: Assertion failed
// ALIVE-NOT: AddressSanitizer
// ALIVE: done ok=1

#include <crtdbg.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
  int k = argc > 1 ? atoi(argv[1]) : 0;
  // A block that reaches the debug heap makes it assert or report damage: both go to stderr, not to a dialog, which would wait.
  _CrtSetReportMode(_CRT_WARN, _CRTDBG_MODE_FILE);
  _CrtSetReportFile(_CRT_WARN, _CRTDBG_FILE_STDERR);
  _CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_FILE);
  _CrtSetReportFile(_CRT_ERROR, _CRTDBG_FILE_STDERR);
  _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
  _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
  char *volatile d =
      (char *)_malloc_dbg(16, _NORMAL_BLOCK, __FILE__, __LINE__);
  char *volatile m = (char *)malloc(16);
  char *volatile a = (char *)_aligned_malloc(64, 64);
  int ok = d && m && a && _msize_dbg(d, _NORMAL_BLOCK) == 16 &&
           _aligned_msize(a, 64, 0) == 64;
  if (k == 0) {
    _free_dbg(d, _NORMAL_BLOCK);
    _free_dbg(d, _NORMAL_BLOCK);
  } else if (k == 1) {
    _aligned_free_dbg(a);
    _aligned_free_dbg(a);
  } else if (k == 2) {
    free(m);
    _free_dbg(m, _NORMAL_BLOCK);
  } else if (k == 3) {
    _free_dbg(d, _NORMAL_BLOCK);
    d = (char *)_realloc_dbg(d, 32, _NORMAL_BLOCK, __FILE__, __LINE__);
  } else if (k == 4) {
    _free_dbg(d, _NORMAL_BLOCK);
    ok = _msize_dbg(d, _NORMAL_BLOCK) == 16;
  }
  if (k == 5) {
    _free_dbg(d, _NORMAL_BLOCK);
    free(m);
    _aligned_free_dbg(a);
  }
  printf("done ok=%d\n", ok);
  return ok ? 0 : 3;
}
