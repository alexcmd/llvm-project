// openrt ASAN-MDD-ALIGNED: with the debug C runtime DLL (/MDd) the
// _aligned_* family and the debug-heap functions are ASan's, as with /MD and
// /MTd: an overflow past an aligned block or an over-aligned operator new is
// reported, and the CRT string functions are intercepted without a message.
// RUN: %clang_cl_asan %Od -MDd %s %Fe%t
// RUN: %run %t 0 2>&1 | FileCheck --check-prefix=OK %s
// RUN: not %run %t 1 2>&1 | FileCheck %s
// RUN: not %run %t 2 2>&1 | FileCheck %s
// RUN: not %run %t 3 2>&1 | FileCheck %s
// OK-NOT: interception_win: unhandled instruction
// OK: done ok=1
// CHECK-NOT: interception_win: unhandled instruction
// CHECK: AddressSanitizer: heap-buffer-overflow

#include <crtdbg.h>
#include <malloc.h>
#include <new>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

struct alignas(64) Big {
  char b[100];
};

int main(int argc, char **argv) {
  int k = argc > 1 ? atoi(argv[1]) : 0;
  Big *one = new Big;
  one->b[99] = 1;
  void *q = _aligned_malloc(100, 256);
  ((char *)q)[99] = 3;
  q = _aligned_realloc(q, 300, 256);
  void *r = _aligned_offset_malloc(40, 32, 8);
  void *z = _aligned_recalloc(nullptr, 10, 10, 128);
  void *d = _malloc_dbg(20, _NORMAL_BLOCK, __FILE__, __LINE__);
  int ok = (uintptr_t)one % 64 == 0 && (uintptr_t)q % 256 == 0 &&
           ((uintptr_t)r + 8) % 32 == 0 && z && ((char *)z)[99] == 0 &&
           _aligned_msize(q, 256, 0) == 300 && ((char *)q)[99] == 3 &&
           _msize_dbg(d, _NORMAL_BLOCK) == 20;
  volatile char *p = k == 1 ? (volatile char *)q
                     : k == 2 ? (volatile char *)one
                              : (volatile char *)d;
  size_t n = k == 1 ? 300 : k == 2 ? sizeof(Big) : 20;
  if (k)
    p[n] = 1;
  delete one;
  _aligned_free(q);
  _aligned_free(r);
  _aligned_free(z);
  _free_dbg(d, _NORMAL_BLOCK);
  printf("done ok=%d\n", ok);
  return ok ? 0 : 3;
}
