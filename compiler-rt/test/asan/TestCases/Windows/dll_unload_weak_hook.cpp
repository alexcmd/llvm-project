// openrt F244: a DLL defines a hook of the runtime and is unloaded. The next
// call of the hook is an access violation; the report says why.
// RUN: %clang_cl_asan %LD %Od -DDLL %s %Fe%t.dll
// RUN: %clang_cl_asan %Od %s %Fe%te.exe
// RUN: not %run %te.exe %t.dll 2>&1 | FileCheck %s

#include <stdio.h>
#include <string.h>
#include <windows.h>

#ifdef DLL
extern "C" void __sanitizer_weak_hook_memcmp(void *, const void *, const void *,
                                             size_t, int) {}
#else
int main(int argc, char **argv) {
  int (*volatile compare)(const void *, const void *, size_t) = memcmp;
  HMODULE dll = LoadLibraryA(argv[1]);
  if (!dll)
    return 0;
  // CHECK: loaded
  fprintf(stderr, "loaded %d\n", compare(argv[0], argv[1], 1));
  FreeLibrary(dll);
  // CHECK: ERROR: AddressSanitizer: access-violation
  // CHECK: HINT: pc is __sanitizer_weak_hook_memcmp, defined by a module that has been unloaded
  return compare(argv[0], argv[1], 1);
}
#endif
