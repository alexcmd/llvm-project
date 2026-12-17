//===--- CLCodeAddress.h - Marker for cl's C7035 ----------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// CL-IDENTITY(MM-PREFETCH-HINT): cl's C7035 "Code address required" for the
// _mm_prefetch hints 6/7 (PREFETCHIT1/PREFETCHIT0).
//
// cl decides it in its optimizer: the operand may become the address of a
// function inside the function that has the call (not by inlining), a call in
// dead code is silent, and each inlined copy is reported. So CodeGen emits a
// call to a marker function with the "dontcall-error" attribute, whose
// remaining copies instruction selection reports.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_LIB_CODEGEN_CLCODEADDRESS_H
#define LLVM_CLANG_LIB_CODEGEN_CLCODEADDRESS_H

#include "llvm/ADT/StringRef.h"

namespace llvm {
class CallInst;
class IRBuilderBase;
class Module;
class PassBuilder;
class Value;
} // namespace llvm

namespace clang {
namespace CodeGen {

/// The marker: void (ptr address, i32 hint).
inline constexpr llvm::StringLiteral CLCodeAddressMarker =
    "__cl_prefetch_code_address_required";

/// Emit "<Mnemonic> [Address]" as inline assembly that only reads *Address.
llvm::CallInst *emitX86PrefetchAsm(llvm::IRBuilderBase &B,
                                   llvm::StringRef Mnemonic,
                                   llvm::Value *Address);

/// Whether \p Address is the address of a function cl takes for hints 6/7.
bool isCLCodeAddress(const llvm::Value *Address);

/// Emit the marker call, reported at the encoded source location \p Loc.
llvm::CallInst *emitCLCodeAddressMarker(llvm::IRBuilderBase &B, llvm::Module &M,
                                        llvm::Value *Address, unsigned Hint,
                                        uint64_t Loc);

/// Add the passes for the marker calls, when \p M has any: before inlining,
/// turn those whose operand is a function by now into the prefetch; keep loops
/// with one from being unrolled (one report per copy in the source).
void registerCLCodeAddressPasses(const llvm::Module &M, llvm::PassBuilder &PB);

} // namespace CodeGen
} // namespace clang

#endif
