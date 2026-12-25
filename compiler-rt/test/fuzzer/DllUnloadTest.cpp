// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

// openrt F244: a target that loads an instrumented DLL and unloads it again
// while the fuzzer runs. Built twice, with -DDLL for the DLL.

#include <stddef.h>
#include <stdint.h>

#ifdef DLL
extern "C" __declspec(dllexport) int Target(const uint8_t *D, size_t N) {
  if (N > 0 && D[0] == 'A')
    return 1;
  if (N > 1 && D[1] == 'B')
    return 2;
  return N > 2 ? 3 : 0;
}
#else
#include <stdlib.h>
#include <string.h>
#include <windows.h>

static HMODULE LoadTargetDll() {
  char Name[1024];
  DWORD Len = GetModuleFileNameA(nullptr, Name, 1000);
  if (Len < 4 || Len >= 1000)
    abort();
  strcpy(Name + Len - 4, "-dll.dll"); // instead of .exe
  return LoadLibraryA(Name);
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *D, size_t N) {
  static const bool Once = getenv("UNLOAD_ONCE") != nullptr;
  static int Run;
  static HMODULE Dll;
  ++Run;
  if (!Dll && (!Once || Run == 1)) {
    Dll = LoadTargetDll();
    if (!Dll)
      abort();
  }
  if (Dll)
    reinterpret_cast<int (*)(const uint8_t *, size_t)>(
        GetProcAddress(Dll, "Target"))(D, N);
  if (Dll && (!Once || Run == 4)) {
    FreeLibrary(Dll);
    Dll = nullptr;
  }
  return 0;
}
#endif
