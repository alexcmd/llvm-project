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
#include "llvm/ToolDrivers/llvm-lib/LinkDefFile.h"

namespace llvm {

/// LNK4197 for an export given again with another ordinal (the first counts),
/// LNK1121 for an ordinal two exports use. lib.exe finds these after the
/// "Creating library" line (LNK1121) and before it (LNK4197).
void warnRepeatedExports(ArrayRef<object::COFFShortExport> Exports,
                         StringRef Path, LibDiag &Diag);
void checkDuplicateOrdinals(ArrayRef<object::COFFShortExport> Exports,
                            StringRef Path, LibDiag &Diag);

} // namespace llvm

#endif
