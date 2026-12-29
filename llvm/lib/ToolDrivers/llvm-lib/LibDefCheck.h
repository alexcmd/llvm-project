//===- LibDefCheck.h - lib.exe's checks of a .def file ---------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TOOLDRIVERS_LLVM_LIB_LIBDEFCHECK_H
#define LLVM_LIB_TOOLDRIVERS_LLVM_LIB_LIBDEFCHECK_H

#include "LibDiag.h"
#include "llvm/Object/COFFImportFile.h"
#include <string>

namespace llvm {

/// Reads a .def line by line as lib.exe 14.51 (measured, F234) and gives its
/// messages, "<path>(<line>) : ...":
///   warning LNK4017: FOO statement not supported for the target platform;
///   ignored
///   warning LNK4087: CONSTANT keyword is obsolete; use DATA
///   fatal error LNK1118: syntax error in 'b' statement
///   fatal error LNK1119: invalid ordinal number '0'
///   fatal error LNK1229: Commit size greater than reserve size in 'HEAPSIZE'
/// Returns the text for parseCOFFModuleDefinition: without the statements
/// that are ignored, exports in the spelling that parser reads.
std::string checkLinkDefFile(StringRef Text, StringRef Path, LibDiag &Diag);

/// LNK4197 for an export given again with another ordinal (the first counts),
/// LNK1121 for an ordinal two exports use. lib.exe finds these after the
/// "Creating library" line (LNK1121) and before it (LNK4197).
void warnRepeatedExports(ArrayRef<object::COFFShortExport> Exports,
                         StringRef Path, LibDiag &Diag);
void checkDuplicateOrdinals(ArrayRef<object::COFFShortExport> Exports,
                            StringRef Path, LibDiag &Diag);

} // namespace llvm

#endif
