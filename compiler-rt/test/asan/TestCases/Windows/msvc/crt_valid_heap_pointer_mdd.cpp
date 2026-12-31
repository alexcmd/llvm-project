// openrt ASAN-MDD-VALID: with the debug C runtime DLL (/MDd) _CrtIsValidHeapPointer is ASan's answer for a live block ASan allocated, at any address inside it (malloc, _malloc_dbg, an aligned block), as cl's ASan answers; the debug heap, which allocates nothing more once ASan is up, answered 0.
// RUN: %clang_cl_asan %Od -MDd %s %Fe%t
// RUN: %run %t 2>&1 | FileCheck --check-prefix=OK %s
// OK-NOT: Assertion failed
// OK-NOT: AddressSanitizer
// OK: done ok=1

#include <crtdbg.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>

int main(void) {
  int on_stack = 0;
  char *p = (char *)malloc(32);
  char *d = (char *)_malloc_dbg(32, _NORMAL_BLOCK, __FILE__, __LINE__);
  char *a = (char *)_aligned_malloc(32, 64);
  int ok = p && d && a && _CrtIsValidHeapPointer(p) &&
           _CrtIsValidHeapPointer(d) && _CrtIsValidHeapPointer(a) &&
           _CrtIsValidHeapPointer(p + 1) && !_CrtIsValidHeapPointer(&on_stack) &&
           !_CrtIsValidHeapPointer(nullptr);
  free(p);
  _free_dbg(d, _NORMAL_BLOCK);
  _aligned_free(a);
  ok = ok && !_CrtIsValidHeapPointer(p);
  printf("done ok=%d\n", ok);
  return ok ? 0 : 3;
}
