//===-- sanitizer_win_interception.cpp --------------------    --*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Windows-specific export surface to provide interception for parts of the
// runtime that are always statically linked, both for overriding user-defined
// functions as well as registering weak functions that the ASAN runtime should
// use over defaults.
//
//===----------------------------------------------------------------------===//

#include "sanitizer_platform.h"
#if SANITIZER_WINDOWS
#  define WIN32_LEAN_AND_MEAN
#  define NOGDI
#  include <windows.h>
#  include <stddef.h>

#  include "interception/interception.h"
#  include "sanitizer_addrhashmap.h"
#  include "sanitizer_common.h"
#  include "sanitizer_internal_defs.h"
#  include "sanitizer_placement_new.h"
#  include "sanitizer_win_immortalize.h"
#  include "sanitizer_win_interception.h"

using namespace __sanitizer;

extern "C" void *__ImageBase;

namespace __sanitizer {

static uptr GetSanitizerDllExport(const char *export_name) {
  const uptr function_address =
      __interception::InternalGetProcAddress(&__ImageBase, export_name);
  if (function_address == 0) {
    Report("ERROR: Failed to find sanitizer DLL export '%s'\n", export_name);
    CHECK("Failed to find sanitizer DLL export" && 0);
  }
  return function_address;
}

// openrt F244: a DLL that takes a weak function from another module (libFuzzer
// from the fuzzed program) registers the address of its own import thunk. The
// runtime would go on jumping there after the DLL is unloaded. Returns the
// function behind an import thunk, any other address as it is: only a jump
// through a read-only pointer counts, the import table is one after loading.
static uptr ResolveImportThunk(uptr function) {
#  if defined(_M_X64) || defined(_M_IX86) || defined(__x86_64__) || \
      defined(__i386__)
  uptr p = function;
  // An incremental link puts a jmp rel32 before the thunk.
  for (int hops = 0; hops < 4; ++hops) {
    const u8 *code = reinterpret_cast<const u8 *>(p);
    s32 operand;
    if (code[0] == 0xE9) {
      internal_memcpy(&operand, code + 1, sizeof(operand));
      p += 5 + static_cast<sptr>(operand);
      continue;
    }
    if (code[0] != 0xFF || code[1] != 0x25)
      return function;
    internal_memcpy(&operand, code + 2, sizeof(operand));
#    if SANITIZER_WORDSIZE == 64
    const uptr slot = p + 6 + static_cast<sptr>(operand);
#    else
    const uptr slot = static_cast<uptr>(operand);
#    endif
    MEMORY_BASIC_INFORMATION info;
    if (!VirtualQuery(reinterpret_cast<void *>(slot), &info, sizeof(info)) ||
        info.State != MEM_COMMIT || info.Protect != PAGE_READONLY)
      return function;
    return *reinterpret_cast<const uptr *>(slot);
  }
#  endif
  return function;
}

// openrt F244: the function each default is replaced with. A module that
// defined it and is unloaded leaves the runtime calling freed memory.
struct WeakRegistration {
  static void *operator new(size_t size) { return InternalAlloc(size); }

  uptr sanitizer_function;
  uptr user_function;
  const char *name;
  WeakRegistration *next;
};
static WeakRegistration *weak_registrations;

// Called under the loader lock, as all of the registration.
static void RememberWeakFunction(uptr sanitizer_function, uptr user_function,
                                 const char *export_name) {
  WeakRegistration *r = weak_registrations;
  while (r && r->sanitizer_function != sanitizer_function) r = r->next;
  if (!r) {
    r = new WeakRegistration;
    r->sanitizer_function = sanitizer_function;
    // The caller's string goes away with its module.
    char *name = internal_strdup(export_name);
    if (char *suffix = internal_strstr(name, "__dll"))
      *suffix = '\0';
    r->name = name;
    r->next = weak_registrations;
    r->user_function = user_function;
    weak_registrations = r;
    return;
  }
  r->user_function = user_function;
}

static void UnloadedWeakFunction() {}

void ReportUnloadedWeakFunction(uptr pc) {
  for (WeakRegistration *r = weak_registrations; r; r = r->next) {
    MEMORY_BASIC_INFORMATION info;
    if (!r->user_function ||
        !VirtualQuery(reinterpret_cast<void *>(r->user_function), &info,
                      sizeof(info)) ||
        info.State == MEM_COMMIT)
      continue;
    if (r->user_function == pc)
      Report(
          "HINT: pc is %s, defined by a module that has been unloaded. The "
          "runtime calls it for the whole process: define it in the program or "
          "keep the module loaded.\n",
          r->name);
    // The rest of the report runs through the same interceptors.
    __interception::OverrideFunction(
        r->sanitizer_function, reinterpret_cast<uptr>(&UnloadedWeakFunction),
        nullptr);
    r->user_function = 0;
  }
}

struct WeakCallbackList {
  explicit constexpr WeakCallbackList(RegisterWeakFunctionCallback cb)
      : callback(cb), next(nullptr) {}

  static void *operator new(size_t size) { return InternalAlloc(size); }

  static void operator delete(void *p) { InternalFree(p); }

  RegisterWeakFunctionCallback callback;
  WeakCallbackList *next;
};
using WeakCallbackMap = AddrHashMap<WeakCallbackList *, 11>;

static WeakCallbackMap *GetWeakCallbackMap() {
  return &immortalize<WeakCallbackMap>();
}

void AddRegisterWeakFunctionCallback(uptr export_address,
                                     RegisterWeakFunctionCallback cb) {
  WeakCallbackMap::Handle h_find_or_create(GetWeakCallbackMap(), export_address,
                                           false, true);
  CHECK(h_find_or_create.exists());
  if (h_find_or_create.created()) {
    *h_find_or_create = new WeakCallbackList(cb);
  } else {
    (*h_find_or_create)->next = new WeakCallbackList(cb);
  }
}

static void RunWeakFunctionCallbacks(uptr export_address) {
  WeakCallbackMap::Handle h_find(GetWeakCallbackMap(), export_address, false,
                                 false);
  if (!h_find.exists()) {
    return;
  }

  WeakCallbackList *list = *h_find;
  do {
    list->callback();
  } while ((list = list->next));
}

}  // namespace __sanitizer

extern "C" __declspec(dllexport) bool __cdecl __sanitizer_override_function(
    const char *export_name, const uptr user_function,
    uptr *const old_user_function) {
  CHECK(export_name);
  CHECK(user_function);

  const uptr sanitizer_function = GetSanitizerDllExport(export_name);

  const bool function_overridden = __interception::OverrideFunction(
      user_function, sanitizer_function, old_user_function);
  if (!function_overridden) {
    Report(
        "ERROR: Failed to override local function at '%p' with sanitizer "
        "function '%s'\n",
        user_function, export_name);
    CHECK("Failed to replace local function with sanitizer version." && 0);
  }

  return function_overridden;
}

extern "C"
    __declspec(dllexport) bool __cdecl __sanitizer_override_function_by_addr(
        const uptr source_function, const uptr target_function,
        uptr *const old_target_function) {
  CHECK(source_function);
  CHECK(target_function);

  const bool function_overridden = __interception::OverrideFunction(
      target_function, source_function, old_target_function);
  if (!function_overridden) {
    Report(
        "ERROR: Failed to override function at '%p' with function at "
        "'%p'\n",
        target_function, source_function);
    CHECK("Failed to apply function override." && 0);
  }

  return function_overridden;
}

extern "C"
    __declspec(dllexport) bool __cdecl __sanitizer_register_weak_function(
        const char *export_name, const uptr registered_function,
        uptr *const old_user_function) {
  CHECK(export_name);
  CHECK(registered_function);

  const uptr sanitizer_function = GetSanitizerDllExport(export_name);
  const uptr user_function = ResolveImportThunk(registered_function);
  if (user_function == sanitizer_function)
    return true;  // Another module forwards to the default: nothing to replace.

  const bool function_overridden = __interception::OverrideFunction(
      sanitizer_function, user_function, old_user_function);
  if (!function_overridden) {
    Report(
        "ERROR: Failed to register local function at '%p' to be used in "
        "place of sanitizer function '%s'\n.",
        user_function, export_name);
    CHECK("Failed to register weak function." && 0);
  }
  RememberWeakFunction(sanitizer_function, user_function, export_name);

  // Note that thread-safety of RunWeakFunctionCallbacks in InitializeFlags
  // depends on __sanitizer_register_weak_functions being called during the
  // loader lock.
  RunWeakFunctionCallbacks(sanitizer_function);

  return function_overridden;
}

#endif  // SANITIZER_WINDOWS
