//===-- asan_malloc_win.cpp -----------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file is a part of AddressSanitizer, an address sanity checker.
//
// Windows-specific malloc interception.
//===----------------------------------------------------------------------===//

#include "sanitizer_common/sanitizer_allocator_interface.h"
#include "sanitizer_common/sanitizer_platform.h"
#if SANITIZER_WINDOWS
#include "asan_allocator.h"
#include "asan_interceptors.h"
#include "asan_internal.h"
#include "asan_stack.h"
#include "interception/interception.h"
#include <stddef.h>

// Intentionally not including windows.h here, to avoid the risk of
// pulling in conflicting declarations of these functions. (With mingw-w64,
// there's a risk of windows.h pulling in stdint.h.)
typedef int BOOL;
typedef void *HANDLE;
typedef const void *LPCVOID;
typedef void *LPVOID;

typedef unsigned long DWORD;
constexpr unsigned long HEAP_ZERO_MEMORY = 0x00000008;
constexpr unsigned long HEAP_REALLOC_IN_PLACE_ONLY = 0x00000010;
constexpr unsigned long HEAP_ALLOCATE_SUPPORTED_FLAGS = (HEAP_ZERO_MEMORY);
constexpr unsigned long HEAP_ALLOCATE_UNSUPPORTED_FLAGS =
    (~HEAP_ALLOCATE_SUPPORTED_FLAGS);
constexpr unsigned long HEAP_FREE_UNSUPPORTED_FLAGS =
    (~HEAP_ALLOCATE_SUPPORTED_FLAGS);
constexpr unsigned long HEAP_REALLOC_UNSUPPORTED_FLAGS =
    (~HEAP_ALLOCATE_SUPPORTED_FLAGS);


extern "C" {
LPVOID WINAPI HeapAlloc(HANDLE hHeap, DWORD dwFlags, size_t dwBytes);
LPVOID WINAPI HeapReAlloc(HANDLE hHeap, DWORD dwFlags, LPVOID lpMem,
                         size_t dwBytes);
BOOL WINAPI HeapFree(HANDLE hHeap, DWORD dwFlags, LPVOID lpMem);
size_t WINAPI HeapSize(HANDLE hHeap, DWORD dwFlags, LPCVOID lpMem);

BOOL WINAPI HeapValidate(HANDLE hHeap, DWORD dwFlags, LPCVOID lpMem);
}

using namespace __asan;

// Marks an allocation as originally zero-size. Must be called on allocations
// that were changed from size 0 to 1 outside of Allocate() (e.g.
// SharedReAlloc).
namespace __asan {
void asan_mark_zero_allocation(void* ptr);
}

// MT: Simply defining functions with the same signature in *.obj
// files overrides the standard functions in the CRT.
// MD: Memory allocation functions are defined in the CRT .dll,
// so we have to intercept them before they are called for the first time.

extern "C" {
__declspec(noinline) size_t _msize(void *ptr) {
  GET_CURRENT_PC_BP_SP;
  (void)sp;
  return asan_malloc_usable_size(ptr, pc, bp);
}

__declspec(noinline) size_t _msize_base(void *ptr) { return _msize(ptr); }

__declspec(noinline) void free(void *ptr) {
  GET_STACK_TRACE_FREE;
  return asan_free(ptr, &stack);
}

__declspec(noinline) void _free_dbg(void *ptr, int) { free(ptr); }

__declspec(noinline) void _free_base(void *ptr) { free(ptr); }

__declspec(noinline) void *malloc(size_t size) {
  GET_STACK_TRACE_MALLOC;
  return asan_malloc(size, &stack);
}

__declspec(noinline) void *_malloc_base(size_t size) { return malloc(size); }

__declspec(noinline) void *_malloc_dbg(size_t size, int, const char *, int) {
  return malloc(size);
}

__declspec(noinline) void *calloc(size_t nmemb, size_t size) {
  GET_STACK_TRACE_MALLOC;
  return asan_calloc(nmemb, size, &stack);
}

__declspec(noinline) void *_calloc_base(size_t nmemb, size_t size) {
  return calloc(nmemb, size);
}

__declspec(noinline) void *_calloc_dbg(size_t nmemb, size_t size, int,
                                       const char *, int) {
  return calloc(nmemb, size);
}

__declspec(noinline) void *_calloc_impl(size_t nmemb, size_t size,
                                        int *errno_tmp) {
  return calloc(nmemb, size);
}

__declspec(noinline) void *realloc(void *ptr, size_t size) {
  GET_STACK_TRACE_MALLOC;
  return asan_realloc(ptr, size, &stack);
}

__declspec(noinline) void *_realloc_dbg(void *ptr, size_t size, int) {
  UNREACHABLE("_realloc_dbg should not exist!");
  return 0;
}

__declspec(noinline) void *_realloc_base(void *ptr, size_t size) {
  return realloc(ptr, size);
}

__declspec(noinline) void *_recalloc(void *p, size_t n, size_t elem_size) {
  if (!p)
    return calloc(n, elem_size);
  const size_t size = n * elem_size;
  if (elem_size != 0 && size / elem_size != n)
    return 0;

  size_t old_size = _msize(p);
  void *new_alloc = malloc(size);
  if (new_alloc) {
    REAL(memcpy)(new_alloc, p, Min<size_t>(size, old_size));
    if (old_size < size)
      REAL(memset)(((u8 *)new_alloc) + old_size, 0, size - old_size);
    free(p);
  }
  return new_alloc;
}

__declspec(noinline) void *_recalloc_base(void *p, size_t n, size_t elem_size) {
  return _recalloc(p, n, elem_size);
}

__declspec(noinline) void *_expand(void *memblock, size_t size) {
  // _expand is used in realloc-like functions to resize the buffer if possible.
  // We don't want memory to stand still while resizing buffers, so return 0.
  return 0;
}

__declspec(noinline) void *_expand_dbg(void *memblock, size_t size) {
  return _expand(memblock, size);
}

__declspec(dllexport) size_t __cdecl __asan_msize(void *ptr) {
  return _msize(ptr);
}
__declspec(dllexport) void __cdecl __asan_free(void *const ptr) { free(ptr); }
__declspec(dllexport) void *__cdecl __asan_malloc(const size_t size) {
  return malloc(size);
}
__declspec(dllexport) void *__cdecl __asan_calloc(const size_t nmemb,
                                                  const size_t size) {
  return calloc(nmemb, size);
}
__declspec(dllexport) void *__cdecl __asan_realloc(void *const ptr,
                                                   const size_t size) {
  return realloc(ptr, size);
}
__declspec(dllexport) void *__cdecl __asan_recalloc(void *const ptr,
                                                    const size_t nmemb,
                                                    const size_t size) {
  return _recalloc(ptr, nmemb, size);
}

// TODO(timurrrr): Might want to add support for _aligned_* allocation
// functions to detect a bit more bugs.  Those functions seem to wrap malloc().

int _CrtDbgReport(int, const char*, int,
                  const char*, const char*, ...) {
  ShowStatsAndAbort();
}

int _CrtDbgReportW(int reportType, const wchar_t*, int,
                   const wchar_t*, const wchar_t*, ...) {
  ShowStatsAndAbort();
}

int _CrtSetReportMode(int, int) {
  return 0;
}
}  // extern "C"

#define OWNED_BY_RTL(heap, memory) \
  (!__sanitizer_get_ownership(memory) && HeapValidate(heap, 0, memory))

INTERCEPTOR_WINAPI(size_t, HeapSize, HANDLE hHeap, DWORD dwFlags,
                   LPCVOID lpMem) {
  // If the RTL allocators are hooked we need to check whether the ASAN
  // allocator owns the pointer we're about to use. Allocations occur before
  // interception takes place, so if it is not owned by the RTL heap we can
  // pass it to the ASAN heap for inspection.
  if (flags()->windows_hook_rtl_allocators) {
    if (!AsanInited() || OWNED_BY_RTL(hHeap, lpMem))
      return REAL(HeapSize)(hHeap, dwFlags, lpMem);
  } else {
    CHECK(dwFlags == 0 && "unsupported heap flags");
  }
  GET_CURRENT_PC_BP_SP;
  (void)sp;
  return asan_malloc_usable_size(lpMem, pc, bp);
}

INTERCEPTOR_WINAPI(LPVOID, HeapAlloc, HANDLE hHeap, DWORD dwFlags,
                   size_t dwBytes) {
  // If the ASAN runtime is not initialized, or we encounter an unsupported
  // flag, fall back to the original allocator.
  if (flags()->windows_hook_rtl_allocators) {
    if (UNLIKELY(!AsanInited() ||
                 (dwFlags & HEAP_ALLOCATE_UNSUPPORTED_FLAGS) != 0)) {
      return REAL(HeapAlloc)(hHeap, dwFlags, dwBytes);
    }
  } else {
    // In the case that we don't hook the rtl allocators,
    // this becomes an assert since there is no failover to the original
    // allocator.
    CHECK((HEAP_ALLOCATE_UNSUPPORTED_FLAGS & dwFlags) != 0 &&
          "unsupported flags");
  }
  GET_STACK_TRACE_MALLOC;
  void *p = asan_malloc(dwBytes, &stack);
  // Reading MSDN suggests that the *entire* usable allocation is zeroed out.
  // Otherwise it is difficult to HeapReAlloc with HEAP_ZERO_MEMORY.
  // https://blogs.msdn.microsoft.com/oldnewthing/20120316-00/?p=8083
  if (p && (dwFlags & HEAP_ZERO_MEMORY)) {
    GET_CURRENT_PC_BP_SP;
    (void)sp;
    auto usable_size = asan_malloc_usable_size(p, pc, bp);
    internal_memset(p, 0, usable_size);
  }
  return p;
}

INTERCEPTOR_WINAPI(BOOL, HeapFree, HANDLE hHeap, DWORD dwFlags, LPVOID lpMem) {
  // Heap allocations happen before this function is hooked, so we must fall
  // back to the original function if the pointer is not from the ASAN heap,
  // or unsupported flags are provided.
  if (flags()->windows_hook_rtl_allocators) {
    if (OWNED_BY_RTL(hHeap, lpMem))
      return REAL(HeapFree)(hHeap, dwFlags, lpMem);
  } else {
    CHECK((HEAP_FREE_UNSUPPORTED_FLAGS & dwFlags) != 0 && "unsupported flags");
  }
  GET_STACK_TRACE_FREE;
  asan_free(lpMem, &stack);
  return true;
}

namespace __asan {
using AllocFunction = LPVOID(WINAPI *)(HANDLE, DWORD, size_t);
using ReAllocFunction = LPVOID(WINAPI *)(HANDLE, DWORD, LPVOID, size_t);
using SizeFunction = size_t(WINAPI *)(HANDLE, DWORD, LPVOID);
using FreeFunction = BOOL(WINAPI *)(HANDLE, DWORD, LPVOID);

void *SharedReAlloc(ReAllocFunction reallocFunc, SizeFunction heapSizeFunc,
                    FreeFunction freeFunc, AllocFunction allocFunc,
                    HANDLE hHeap, DWORD dwFlags, LPVOID lpMem, size_t dwBytes) {
  CHECK(reallocFunc && heapSizeFunc && freeFunc && allocFunc);
  GET_STACK_TRACE_MALLOC;
  GET_CURRENT_PC_BP_SP;
  (void)sp;
  if (flags()->windows_hook_rtl_allocators) {
    enum AllocationOwnership { NEITHER = 0, ASAN = 1, RTL = 2 };
    AllocationOwnership ownershipState;
    bool owned_rtlalloc = false;
    bool owned_asan = __sanitizer_get_ownership(lpMem);

    if (!owned_asan)
      owned_rtlalloc = HeapValidate(hHeap, 0, lpMem);

    if (owned_asan && !owned_rtlalloc)
      ownershipState = ASAN;
    else if (!owned_asan && owned_rtlalloc)
      ownershipState = RTL;
    else if (!owned_asan && !owned_rtlalloc)
      ownershipState = NEITHER;

    // If this heap block which was allocated before the ASAN
    // runtime came up, use the real HeapFree function.
    if (UNLIKELY(!AsanInited())) {
      return reallocFunc(hHeap, dwFlags, lpMem, dwBytes);
    }
    bool only_asan_supported_flags =
        (HEAP_REALLOC_UNSUPPORTED_FLAGS & dwFlags) == 0;

    if (ownershipState == RTL ||
        (ownershipState == NEITHER && !only_asan_supported_flags)) {
      if (only_asan_supported_flags) {
        // if this is a conversion to ASAN upported flags, transfer this
        // allocation to the ASAN allocator
        void *replacement_alloc;
        if (dwFlags & HEAP_ZERO_MEMORY)
          replacement_alloc = asan_calloc(1, dwBytes, &stack);
        else
          replacement_alloc = asan_malloc(dwBytes, &stack);
        if (replacement_alloc) {
          size_t old_size = heapSizeFunc(hHeap, dwFlags, lpMem);
          if (old_size == ((size_t)0) - 1) {
            asan_free(replacement_alloc, &stack);
            return nullptr;
          }
          REAL(memcpy)(replacement_alloc, lpMem, old_size);
          freeFunc(hHeap, dwFlags, lpMem);
        }
        return replacement_alloc;
      } else {
        // owned by rtl or neither with unsupported ASAN flags,
        // just pass back to original allocator
        CHECK(ownershipState == RTL || ownershipState == NEITHER);
        CHECK(!only_asan_supported_flags);
        return reallocFunc(hHeap, dwFlags, lpMem, dwBytes);
      }
    }

    if (dwFlags & HEAP_REALLOC_IN_PLACE_ONLY) {
      size_t old_usable_size = asan_malloc_usable_size(lpMem, pc, bp);
      if (dwBytes == old_usable_size) {
        // Nothing to change, return the current pointer.
        return lpMem;
      } else if (dwBytes >= old_usable_size) {
        // Growing with HEAP_REALLOC_IN_PLACE_ONLY is not supported.
        return nullptr;
      } else {
        // Shrinking with HEAP_REALLOC_IN_PLACE_ONLY is not yet supported.
        // For now return the current pointer and
        // leave the allocation size as it is.
        return lpMem;
      }
    }

    if (ownershipState == ASAN && !only_asan_supported_flags) {
      // Conversion to unsupported flags allocation,
      // transfer this allocation back to the original allocator.
      void *replacement_alloc = allocFunc(hHeap, dwFlags, dwBytes);
      size_t old_usable_size = 0;
      if (replacement_alloc) {
        old_usable_size = asan_malloc_usable_size(lpMem, pc, bp);
        REAL(memcpy)(replacement_alloc, lpMem,
                     Min<size_t>(dwBytes, old_usable_size));
        asan_free(lpMem, &stack);
      }
      return replacement_alloc;
    }

    CHECK((ownershipState == ASAN || ownershipState == NEITHER) &&
          only_asan_supported_flags);
    // At this point we should either be ASAN owned with ASAN supported flags
    // or we owned by neither and have supported flags.
    // Pass through even when it's neither since this could be a null realloc or
    // UAF that ASAN needs to catch.
  } else {
    CHECK((HEAP_REALLOC_UNSUPPORTED_FLAGS & dwFlags) != 0 &&
          "unsupported flags");
  }
  // asan_realloc will never reallocate in place, so for now this flag is
  // unsupported until we figure out a way to fake this.
  if (dwFlags & HEAP_REALLOC_IN_PLACE_ONLY)
    return nullptr;

  // HeapReAlloc and HeapAlloc both happily accept 0 sized allocations.
  // passing a 0 size into asan_realloc will free the allocation.
  // To avoid this and keep behavior consistent, fudge the size if 0.
  // (asan_malloc already does this)
  bool was_zero_size = (dwBytes == 0);
  if (was_zero_size)
    dwBytes = 1;

  size_t old_size;
  if (dwFlags & HEAP_ZERO_MEMORY)
    old_size = asan_malloc_usable_size(lpMem, pc, bp);

  void *ptr = asan_realloc(lpMem, dwBytes, &stack);
  if (ptr == nullptr)
    return nullptr;

  if (was_zero_size)
    asan_mark_zero_allocation(ptr);

  if (dwFlags & HEAP_ZERO_MEMORY) {
    size_t new_size = asan_malloc_usable_size(ptr, pc, bp);
    if (old_size < new_size)
      REAL(memset)(((u8 *)ptr) + old_size, 0, new_size - old_size);
  }

  return ptr;
}
}  // namespace __asan

INTERCEPTOR_WINAPI(LPVOID, HeapReAlloc, HANDLE hHeap, DWORD dwFlags,
                   LPVOID lpMem, size_t dwBytes) {
  return SharedReAlloc(REAL(HeapReAlloc), (SizeFunction)REAL(HeapSize),
                       REAL(HeapFree), REAL(HeapAlloc), hHeap, dwFlags, lpMem,
                       dwBytes);
}

// The following functions are undocumented and subject to change.
// However, hooking them is necessary to hook Windows heap
// allocations with detours and their definitions are unlikely to change.
// Comments in /minkernel/ntos/rtl/heappublic.c indicate that these functions
// are part of the heap's public interface.
typedef unsigned long LOGICAL;

// This function is documented as part of the Driver Development Kit but *not*
// the Windows Development Kit.
LOGICAL RtlFreeHeap(void* HeapHandle, DWORD Flags,
                            void* BaseAddress);

// This function is documented as part of the Driver Development Kit but *not*
// the Windows Development Kit.
void* RtlAllocateHeap(void* HeapHandle, DWORD Flags, size_t Size);

// This function is completely undocumented.
void*
RtlReAllocateHeap(void* HeapHandle, DWORD Flags, void* BaseAddress,
                  size_t Size);

// This function is completely undocumented.
size_t RtlSizeHeap(void* HeapHandle, DWORD Flags, void* BaseAddress);

INTERCEPTOR_WINAPI(size_t, RtlSizeHeap, HANDLE HeapHandle, DWORD Flags,
                   void* BaseAddress) {
  if (!flags()->windows_hook_rtl_allocators ||
      UNLIKELY(!AsanInited() || OWNED_BY_RTL(HeapHandle, BaseAddress))) {
    return REAL(RtlSizeHeap)(HeapHandle, Flags, BaseAddress);
  }
  GET_CURRENT_PC_BP_SP;
  (void)sp;
  return asan_malloc_usable_size(BaseAddress, pc, bp);
}

INTERCEPTOR_WINAPI(BOOL, RtlFreeHeap, HANDLE HeapHandle, DWORD Flags,
                   void* BaseAddress) {
  // Heap allocations happen before this function is hooked, so we must fall
  // back to the original function if the pointer is not from the ASAN heap, or
  // unsupported flags are provided.
  if (!flags()->windows_hook_rtl_allocators ||
      UNLIKELY((HEAP_FREE_UNSUPPORTED_FLAGS & Flags) != 0 ||
               OWNED_BY_RTL(HeapHandle, BaseAddress))) {
    return REAL(RtlFreeHeap)(HeapHandle, Flags, BaseAddress);
  }
  GET_STACK_TRACE_FREE;
  asan_free(BaseAddress, &stack);
  return true;
}

INTERCEPTOR_WINAPI(void*, RtlAllocateHeap, HANDLE HeapHandle, DWORD Flags,
                   size_t Size) {
  // If the ASAN runtime is not initialized, or we encounter an unsupported
  // flag, fall back to the original allocator.
  if (!flags()->windows_hook_rtl_allocators ||
      UNLIKELY(!AsanInited() ||
               (Flags & HEAP_ALLOCATE_UNSUPPORTED_FLAGS) != 0)) {
    return REAL(RtlAllocateHeap)(HeapHandle, Flags, Size);
  }
  GET_STACK_TRACE_MALLOC;
  void *p;
  // Reading MSDN suggests that the *entire* usable allocation is zeroed out.
  // Otherwise it is difficult to HeapReAlloc with HEAP_ZERO_MEMORY.
  // https://blogs.msdn.microsoft.com/oldnewthing/20120316-00/?p=8083
  if (Flags & HEAP_ZERO_MEMORY) {
    p = asan_calloc(Size, 1, &stack);
  } else {
    p = asan_malloc(Size, &stack);
  }
  return p;
}

INTERCEPTOR_WINAPI(void*, RtlReAllocateHeap, HANDLE HeapHandle, DWORD Flags,
                   void* BaseAddress, size_t Size) {
  // If it's actually a heap block which was allocated before the ASAN runtime
  // came up, use the real RtlFreeHeap function.
  if (!flags()->windows_hook_rtl_allocators)
    return REAL(RtlReAllocateHeap)(HeapHandle, Flags, BaseAddress, Size);

  return SharedReAlloc(REAL(RtlReAllocateHeap), REAL(RtlSizeHeap),
                       REAL(RtlFreeHeap), REAL(RtlAllocateHeap), HeapHandle,
                       Flags, BaseAddress, Size);
}

// openrt ASAN-MDD-ALIGNED: the debug C runtime DLL of /MDd (ucrtbased.dll)
// serves the _aligned_* family and the debug-heap functions (_malloc_dbg and
// the others) from its own debug heap; the overrides of malloc and free do
// not reach it, and an overflow past an aligned block went unreported under
// /MDd (under /MD the release DLL's _aligned_* allocate through _malloc_base,
// under /MTd asan_malloc_win_thunk.cpp defines both families). They are
// overridden in that DLL: aligned blocks as aligned ASan chunks, the
// debug-heap functions as their release forms. A
// block the debug heap gave out before the overrides goes back to it.
extern "C" void *WINAPI GetModuleHandleA(const char *module_name);

namespace __asan {
const void *asan_chunk_begin_in_quarantine(const void *p);
bool asan_allocator_owns_memory(const void *p);
}

namespace {
struct DbgCrtReal {
  uptr malloc_dbg, calloc_dbg, realloc_dbg, recalloc_dbg, free_dbg, msize_dbg,
      expand_dbg, aligned_free, aligned_free_dbg, aligned_msize,
      aligned_msize_dbg, aligned_realloc, aligned_realloc_dbg,
      aligned_offset_realloc, aligned_offset_realloc_dbg, aligned_recalloc,
      aligned_recalloc_dbg, aligned_offset_recalloc,
      aligned_offset_recalloc_dbg, is_valid_heap_pointer;
} dbg_real;

// A freed block is ASan's too: the debug heap reads a header before the pointer, in ASan's redzone.
bool OwnedBlock(void *p) { return p && __asan::asan_allocator_owns_memory(p); }
void *AlignedChunk(void *p) {
  return const_cast<void *>(__asan::asan_chunk_begin_in_quarantine(p));
}
bool OwnedAligned(void *p) { return p && AlignedChunk(p); }

// An aligned block is one ASan chunk aligned at align, p = chunk + pad with
// (p + offset) % align == 0; it ends at p + size, so the first byte past it
// is a heap-buffer-overflow. No header: the chunk is found from p.
__declspec(noinline) void *AlignedOffsetMalloc(size_t size, size_t align,
                                               size_t offset) {
  if (!align || (align & (align - 1)) || (size && offset >= size))
    return nullptr;
  if (align < sizeof(void *))
    align = sizeof(void *);
  size_t pad = (align - offset % align) % align;
  if (size + pad < size)
    return nullptr;
  GET_STACK_TRACE_MALLOC;
  char *raw = static_cast<char *>(asan_memalign(align, size + pad, &stack));
  return raw ? raw + pad : nullptr;
}

size_t AlignedSize(void *p) {
  void *raw = AlignedChunk(p);
  return _msize(raw) - ((char *)p - (char *)raw);
}

void AlignedFree(void *p) {
  if (p)
    free(AlignedChunk(p));
}

void *AlignedOffsetRealloc(void *p, size_t size, size_t align, size_t offset) {
  if (!p)
    return AlignedOffsetMalloc(size, align, offset);
  if (!size) {
    AlignedFree(p);
    return nullptr;
  }
  char *n = static_cast<char *>(AlignedOffsetMalloc(size, align, offset));
  if (!n)
    return nullptr;
  REAL(memcpy)(n, p, Min<size_t>(AlignedSize(p), size));
  AlignedFree(p);
  return n;
}

void *AlignedOffsetRecalloc(void *p, size_t count, size_t size, size_t align,
                            size_t offset) {
  if (size && count > (size_t)-1 / size)
    return nullptr;
  size_t total = count * size;
  size_t old = p ? AlignedSize(p) : 0;
  char *n = static_cast<char *>(AlignedOffsetRealloc(p, total, align, offset));
  if (n && old < total)
    REAL(memset)(n + old, 0, total - old);
  return n;
}

typedef void (*FreeDbgFn)(void *, int);
typedef size_t (*MsizeDbgFn)(void *, int);
typedef void *(*ReallocDbgFn)(void *, size_t, int, const char *, int);
typedef void *(*RecallocDbgFn)(void *, size_t, size_t, int, const char *, int);
typedef void (*AlignedFreeFn)(void *);
typedef size_t (*AlignedMsizeFn)(void *, size_t, size_t);
typedef void *(*AlignedReallocFn)(void *, size_t, size_t);
typedef void *(*AlignedReallocDbgFn)(void *, size_t, size_t, const char *,
                                     int);
typedef void *(*AlignedOffsetReallocFn)(void *, size_t, size_t, size_t);
typedef void *(*AlignedOffsetReallocDbgFn)(void *, size_t, size_t, size_t,
                                           const char *, int);
typedef void *(*AlignedRecallocFn)(void *, size_t, size_t, size_t);
typedef void *(*AlignedRecallocDbgFn)(void *, size_t, size_t, size_t,
                                      const char *, int);
typedef void *(*AlignedOffsetRecallocFn)(void *, size_t, size_t, size_t,
                                         size_t);
typedef void *(*AlignedOffsetRecallocDbgFn)(void *, size_t, size_t, size_t,
                                            size_t, const char *, int);

__declspec(noinline) void *DbgMalloc(size_t size, int, const char *, int) {
  return malloc(size);
}
__declspec(noinline) void *DbgCalloc(size_t n, size_t size, int, const char *,
                                     int) {
  return calloc(n, size);
}
__declspec(noinline) void *DbgRealloc(void *p, size_t size, int type,
                                      const char *file, int line) {
  if (p && !OwnedBlock(p))
    return ((ReallocDbgFn)dbg_real.realloc_dbg)(p, size, type, file, line);
  return realloc(p, size);
}
__declspec(noinline) void *DbgRecalloc(void *p, size_t n, size_t size,
                                       int type, const char *file, int line) {
  if (p && !OwnedBlock(p))
    return ((RecallocDbgFn)dbg_real.recalloc_dbg)(p, n, size, type, file,
                                                   line);
  return _recalloc(p, n, size);
}
__declspec(noinline) void DbgFree(void *p, int type) {
  if (p && !OwnedBlock(p))
    return ((FreeDbgFn)dbg_real.free_dbg)(p, type);
  free(p);
}
typedef int (*IsValidHeapPointerFn)(const void *);
// A live ASan block is valid at any address inside it; anything else is the debug heap's own question.
__declspec(noinline) int IsValidHeapPointer(const void *p) {
  if (__sanitizer_get_allocated_begin(p))
    return 1;
  return ((IsValidHeapPointerFn)dbg_real.is_valid_heap_pointer)(p);
}
__declspec(noinline) size_t DbgMsize(void *p, int type) {
  if (p && !OwnedBlock(p))
    return ((MsizeDbgFn)dbg_real.msize_dbg)(p, type);
  return _msize(p);
}
__declspec(noinline) void *DbgExpand(void *p, size_t size, int type,
                                     const char *file, int line) {
  if (p && !OwnedBlock(p))
    return ((ReallocDbgFn)dbg_real.expand_dbg)(p, size, type, file, line);
  return nullptr;
}

__declspec(noinline) void *AlMalloc(size_t size, size_t align) {
  return AlignedOffsetMalloc(size, align, 0);
}
__declspec(noinline) void *AlMallocDbg(size_t size, size_t align, const char *,
                                       int) {
  return AlignedOffsetMalloc(size, align, 0);
}
__declspec(noinline) void *AlOffsetMalloc(size_t size, size_t align,
                                          size_t offset) {
  return AlignedOffsetMalloc(size, align, offset);
}
__declspec(noinline) void *AlOffsetMallocDbg(size_t size, size_t align,
                                             size_t offset, const char *,
                                             int) {
  return AlignedOffsetMalloc(size, align, offset);
}
__declspec(noinline) void AlFree(void *p) {
  if (p && !OwnedAligned(p))
    return ((AlignedFreeFn)dbg_real.aligned_free)(p);
  AlignedFree(p);
}
__declspec(noinline) void AlFreeDbg(void *p) {
  if (p && !OwnedAligned(p))
    return ((AlignedFreeFn)dbg_real.aligned_free_dbg)(p);
  AlignedFree(p);
}
__declspec(noinline) size_t AlMsize(void *p, size_t align, size_t offset) {
  if (p && !OwnedAligned(p))
    return ((AlignedMsizeFn)dbg_real.aligned_msize)(p, align, offset);
  return p ? AlignedSize(p) : (size_t)-1;
}
__declspec(noinline) size_t AlMsizeDbg(void *p, size_t align, size_t offset) {
  if (p && !OwnedAligned(p))
    return ((AlignedMsizeFn)dbg_real.aligned_msize_dbg)(p, align, offset);
  return p ? AlignedSize(p) : (size_t)-1;
}
__declspec(noinline) void *AlRealloc(void *p, size_t size, size_t align) {
  if (p && !OwnedAligned(p))
    return ((AlignedReallocFn)dbg_real.aligned_realloc)(p, size, align);
  return AlignedOffsetRealloc(p, size, align, 0);
}
__declspec(noinline) void *AlReallocDbg(void *p, size_t size, size_t align,
                                        const char *file, int line) {
  if (p && !OwnedAligned(p))
    return ((AlignedReallocDbgFn)dbg_real.aligned_realloc_dbg)(p, size, align,
                                                               file, line);
  return AlignedOffsetRealloc(p, size, align, 0);
}
__declspec(noinline) void *AlOffsetRealloc(void *p, size_t size, size_t align,
                                           size_t offset) {
  if (p && !OwnedAligned(p))
    return ((AlignedOffsetReallocFn)dbg_real.aligned_offset_realloc)(
        p, size, align, offset);
  return AlignedOffsetRealloc(p, size, align, offset);
}
__declspec(noinline) void *AlOffsetReallocDbg(void *p, size_t size,
                                              size_t align, size_t offset,
                                              const char *file, int line) {
  if (p && !OwnedAligned(p))
    return ((AlignedOffsetReallocDbgFn)dbg_real.aligned_offset_realloc_dbg)(
        p, size, align, offset, file, line);
  return AlignedOffsetRealloc(p, size, align, offset);
}
__declspec(noinline) void *AlRecalloc(void *p, size_t count, size_t size,
                                      size_t align) {
  if (p && !OwnedAligned(p))
    return ((AlignedRecallocFn)dbg_real.aligned_recalloc)(p, count, size,
                                                          align);
  return AlignedOffsetRecalloc(p, count, size, align, 0);
}
__declspec(noinline) void *AlRecallocDbg(void *p, size_t count, size_t size,
                                         size_t align, const char *file,
                                         int line) {
  if (p && !OwnedAligned(p))
    return ((AlignedRecallocDbgFn)dbg_real.aligned_recalloc_dbg)(
        p, count, size, align, file, line);
  return AlignedOffsetRecalloc(p, count, size, align, 0);
}
__declspec(noinline) void *AlOffsetRecalloc(void *p, size_t count, size_t size,
                                            size_t align, size_t offset) {
  if (p && !OwnedAligned(p))
    return ((AlignedOffsetRecallocFn)dbg_real.aligned_offset_recalloc)(
        p, count, size, align, offset);
  return AlignedOffsetRecalloc(p, count, size, align, offset);
}
__declspec(noinline) void *AlOffsetRecallocDbg(void *p, size_t count,
                                               size_t size, size_t align,
                                               size_t offset, const char *file,
                                               int line) {
  if (p && !OwnedAligned(p))
    return ((AlignedOffsetRecallocDbgFn)dbg_real.aligned_offset_recalloc_dbg)(
        p, count, size, align, offset, file, line);
  return AlignedOffsetRecalloc(p, count, size, align, offset);
}

void OverrideInDebugCrt(void *module, const char *name, uptr new_func,
                        uptr *real = nullptr) {
  uptr f = __interception::InternalGetProcAddress(module, name);
  if (!f || !__interception::OverrideFunction(f, new_func, real))
    VPrintf(2, "Failed to override ucrtbased.dll function %s\n", name);
}

void ReplaceDebugCrtMalloc() {
  void *m = GetModuleHandleA("ucrtbased.dll");
  if (!m)
    return;
  // The ones with a real_ go back to the debug heap with its own blocks.
  OverrideInDebugCrt(m, "_malloc_dbg", (uptr)DbgMalloc);
  OverrideInDebugCrt(m, "_calloc_dbg", (uptr)DbgCalloc);
  OverrideInDebugCrt(m, "_realloc_dbg", (uptr)DbgRealloc,
                     &dbg_real.realloc_dbg);
  OverrideInDebugCrt(m, "_recalloc_dbg", (uptr)DbgRecalloc,
                     &dbg_real.recalloc_dbg);
  OverrideInDebugCrt(m, "_free_dbg", (uptr)DbgFree, &dbg_real.free_dbg);
  OverrideInDebugCrt(m, "_msize_dbg", (uptr)DbgMsize, &dbg_real.msize_dbg);
  OverrideInDebugCrt(m, "_expand_dbg", (uptr)DbgExpand, &dbg_real.expand_dbg);
  OverrideInDebugCrt(m, "_CrtIsValidHeapPointer", (uptr)IsValidHeapPointer,
                     &dbg_real.is_valid_heap_pointer);
  OverrideInDebugCrt(m, "_aligned_malloc", (uptr)AlMalloc);
  OverrideInDebugCrt(m, "_aligned_malloc_dbg", (uptr)AlMallocDbg);
  OverrideInDebugCrt(m, "_aligned_offset_malloc", (uptr)AlOffsetMalloc);
  OverrideInDebugCrt(m, "_aligned_offset_malloc_dbg", (uptr)AlOffsetMallocDbg);
  OverrideInDebugCrt(m, "_aligned_free", (uptr)AlFree, &dbg_real.aligned_free);
  OverrideInDebugCrt(m, "_aligned_free_dbg", (uptr)AlFreeDbg,
                     &dbg_real.aligned_free_dbg);
  OverrideInDebugCrt(m, "_aligned_msize", (uptr)AlMsize,
                     &dbg_real.aligned_msize);
  OverrideInDebugCrt(m, "_aligned_msize_dbg", (uptr)AlMsizeDbg,
                     &dbg_real.aligned_msize_dbg);
  OverrideInDebugCrt(m, "_aligned_realloc", (uptr)AlRealloc,
                     &dbg_real.aligned_realloc);
  OverrideInDebugCrt(m, "_aligned_realloc_dbg", (uptr)AlReallocDbg,
                     &dbg_real.aligned_realloc_dbg);
  OverrideInDebugCrt(m, "_aligned_offset_realloc", (uptr)AlOffsetRealloc,
                     &dbg_real.aligned_offset_realloc);
  OverrideInDebugCrt(m, "_aligned_offset_realloc_dbg",
                     (uptr)AlOffsetReallocDbg,
                     &dbg_real.aligned_offset_realloc_dbg);
  OverrideInDebugCrt(m, "_aligned_recalloc", (uptr)AlRecalloc,
                     &dbg_real.aligned_recalloc);
  OverrideInDebugCrt(m, "_aligned_recalloc_dbg", (uptr)AlRecallocDbg,
                     &dbg_real.aligned_recalloc_dbg);
  OverrideInDebugCrt(m, "_aligned_offset_recalloc", (uptr)AlOffsetRecalloc,
                     &dbg_real.aligned_offset_recalloc);
  OverrideInDebugCrt(m, "_aligned_offset_recalloc_dbg",
                     (uptr)AlOffsetRecallocDbg,
                     &dbg_real.aligned_offset_recalloc_dbg);
}
}  // namespace

namespace __asan {

static void TryToOverrideFunction(const char *fname, uptr new_func) {
  // Failure here is not fatal. The CRT may not be present, and different CRT
  // versions use different symbols.
  if (!__interception::OverrideFunction(fname, new_func))
    VPrintf(2, "Failed to override function %s\n", fname);
}

void ReplaceSystemMalloc() {
  TryToOverrideFunction("free", (uptr)free);
  TryToOverrideFunction("_free_base", (uptr)free);
  TryToOverrideFunction("malloc", (uptr)malloc);
  TryToOverrideFunction("_malloc_base", (uptr)malloc);
  TryToOverrideFunction("_malloc_crt", (uptr)malloc);
  TryToOverrideFunction("calloc", (uptr)calloc);
  TryToOverrideFunction("_calloc_base", (uptr)calloc);
  TryToOverrideFunction("_calloc_crt", (uptr)calloc);
  TryToOverrideFunction("realloc", (uptr)realloc);
  TryToOverrideFunction("_realloc_base", (uptr)realloc);
  TryToOverrideFunction("_realloc_crt", (uptr)realloc);
  TryToOverrideFunction("_recalloc", (uptr)_recalloc);
  TryToOverrideFunction("_recalloc_base", (uptr)_recalloc);
  TryToOverrideFunction("_recalloc_crt", (uptr)_recalloc);
  TryToOverrideFunction("_msize", (uptr)_msize);
  TryToOverrideFunction("_msize_base", (uptr)_msize);
  TryToOverrideFunction("_expand", (uptr)_expand);
  TryToOverrideFunction("_expand_base", (uptr)_expand);
  ReplaceDebugCrtMalloc();

  if (flags()->windows_hook_rtl_allocators) {
    ASAN_INTERCEPT_FUNC(HeapSize);
    ASAN_INTERCEPT_FUNC(HeapFree);
    ASAN_INTERCEPT_FUNC(HeapReAlloc);
    ASAN_INTERCEPT_FUNC(HeapAlloc);

    // Undocumented functions must be intercepted by name, not by symbol.
    __interception::OverrideFunction("RtlSizeHeap", (uptr)WRAP(RtlSizeHeap),
                                     (uptr *)&REAL(RtlSizeHeap));
    __interception::OverrideFunction("RtlFreeHeap", (uptr)WRAP(RtlFreeHeap),
                                     (uptr *)&REAL(RtlFreeHeap));
    __interception::OverrideFunction("RtlReAllocateHeap",
                                     (uptr)WRAP(RtlReAllocateHeap),
                                     (uptr *)&REAL(RtlReAllocateHeap));
    __interception::OverrideFunction("RtlAllocateHeap",
                                     (uptr)WRAP(RtlAllocateHeap),
                                     (uptr *)&REAL(RtlAllocateHeap));
  } else {
#define INTERCEPT_UCRT_FUNCTION(func)                                  \
  if (!INTERCEPT_FUNCTION_DLLIMPORT(                                   \
          "ucrtbase.dll", "api-ms-win-core-heap-l1-1-0.dll", func)) {  \
    VPrintf(2, "Failed to intercept ucrtbase.dll import %s\n", #func); \
  }
    INTERCEPT_UCRT_FUNCTION(HeapAlloc);
    INTERCEPT_UCRT_FUNCTION(HeapFree);
    INTERCEPT_UCRT_FUNCTION(HeapReAlloc);
    INTERCEPT_UCRT_FUNCTION(HeapSize);
#undef INTERCEPT_UCRT_FUNCTION
  }
  // Recent versions of ucrtbase.dll appear to be built with PGO and LTCG, which
  // enable cross-module inlining. This means our _malloc_base hook won't catch
  // all CRT allocations. This code here patches the import table of
  // ucrtbase.dll so that all attempts to use the lower-level win32 heap
  // allocation API will be directed to ASan's heap. We don't currently
  // intercept all calls to HeapAlloc. If we did, we would have to check on
  // HeapFree whether the pointer came from ASan of from the system.
}
}  // namespace __asan

#endif  // _WIN32
