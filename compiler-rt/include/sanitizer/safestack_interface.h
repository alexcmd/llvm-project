//===-- sanitizer/safestack_interface.h -------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file is a part of SafeStack.
//
// Public interface header.
//===----------------------------------------------------------------------===//
#ifndef SANITIZER_SAFESTACK_INTERFACE_H
#define SANITIZER_SAFESTACK_INTERFACE_H

// openrt CL-IDENTITY: cl's environment has no <sanitizer/safestack_interface.h>.
// In cl identity (_MSC_VER without __clang__) the include goes on to the
// next include directory, so it fails as under cl unless one has it.
#if defined(_MSC_VER) && !defined(__clang__)
#include_next <sanitizer/safestack_interface.h>
#else

#include <sanitizer/common_interface_defs.h>

#ifdef __cplusplus
extern "C" {
#endif

/// Returns the current unsafe stack pointer of the current thread.
const void *SANITIZER_CDECL __safestack_get_unsafe_stack_ptr(void);

/// Returns a pointer to the bottom of the unsafe stack of the current thread.
const void *SANITIZER_CDECL __safestack_get_unsafe_stack_bottom(void);

/// Returns a pointer to the top of the unsafe stack of the current thread.
const void *SANITIZER_CDECL __safestack_get_unsafe_stack_top(void);

/// Returns a pointer to the top of the unsafe sigalt stack of the current
/// thread.
const void *SANITIZER_CDECL __safestack_get_unsafe_sigalt_stack_ptr(void);

/// Returns a pointer to the bottom of the unsafe sigalt stack of the current
/// thread.
const void *SANITIZER_CDECL __safestack_get_unsafe_sigalt_stack_bottom(void);

/// Returns a pointer to the top of the unsafe sigalt stack of the current
/// thread.
const void *SANITIZER_CDECL __safestack_get_unsafe_sigalt_stack_top(void);

/// Set a new unsafe signal stack context to be used if SA_ONSTACK is set.
int SANITIZER_CDECL __safestack_unsafe_sigaltstack(size_t ss_size);

#ifdef __cplusplus
} // extern "C"
#endif

#endif // cl identity

#endif // SANITIZER_SAFESTACK_INTERFACE_H
