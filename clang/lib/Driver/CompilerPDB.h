//===--- CompilerPDB.h - The compiler PDB of clang-cl /Zi -------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_LIB_DRIVER_COMPILERPDB_H
#define LLVM_CLANG_LIB_DRIVER_COMPILERPDB_H

#include "clang/Basic/LLVM.h"
#include "llvm/ADT/StringRef.h"
#include <string>

namespace llvm::opt {
class ArgList;
}

namespace clang::driver {

/// The program database cl would use for this command line: /Fd<file>,
/// /Fd<dir>\ or vc140.pdb. Empty without /Zi or /ZI (the last of /Z7, /Zi and
/// /ZI wins).
std::string getCLCompilerPDBName(const llvm::opt::ArgList &Args);

/// B13, cl 14.51 (observed): /ZI also writes a minimal rebuild file next to
/// the program database, with its name and the extension .idb (vc140.idb,
/// /Fdfoo.pdb: foo.idb, /Fdfoo.x: foo.idb). Empty unless /ZI is the last of
/// /Z7, /Zi and /ZI. Ours is a program database without types like the
/// compiler PDB; nothing reads it.
std::string getCLCompilerIDBName(const llvm::opt::ArgList &Args);

/// Make \p Path (absolute) a program database with a current modification time.
/// A new one is written without types (they stay in the objects) and appears
/// under its name complete; an existing one, also one of the linker, keeps its
/// contents. One that another process holds open is left alone.
/// \returns false if cl could not open the file either: no such directory, not
/// a program database, read-only.
bool updateCLCompilerPDB(StringRef Path);

} // namespace clang::driver

#endif
