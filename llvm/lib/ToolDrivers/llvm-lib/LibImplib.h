//===- LibImplib.h - link /LIB /DEF import library from objects -*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// LIB-DEF-FROMOBJ: link.exe /LIB with /DEF (bare or /DEF:file) builds an
// import library and an exports object (.exp) instead of an archive. The
// exports are the /EXPORT directives of the input objects, the .def EXPORTS
// and the command line /EXPORT options (probed with link 14.51.36231).
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TOOLDRIVERS_LLVM_LIB_LIBIMPLIB_H
#define LLVM_LIB_TOOLDRIVERS_LLVM_LIB_LIBIMPLIB_H

#include "llvm/ADT/StringRef.h"
#include "llvm/ADT/StringSet.h"
#include "llvm/BinaryFormat/COFF.h"
#include "llvm/Object/COFFImportFile.h"
#include "llvm/Support/Error.h"
#include "llvm/Support/MemoryBufferRef.h"
#include <string>
#include <vector>

namespace llvm {
namespace libimplib {

/// Parses a link.exe export spec
/// "entry[=internal][,@ordinal[,NONAME]][,DATA][,PRIVATE]" (the part after
/// "/EXPORT:"). Name is the internal name, ExtName the entry name when the
/// two differ (as COFFModuleDefinition does).
Error parseExportSpec(StringRef Spec, object::COFFShortExport &E);

/// Appends the /EXPORT (and -export) directives of a COFF object's .drectve
/// sections. Non-COFF inputs (archives, bitcode) contribute nothing.
Error collectDirectiveExports(MemoryBufferRef MB,
                              std::vector<object::COFFShortExport> &Exports);

/// Drops duplicate entry names (first one wins), sorts by entry name and
/// assigns ordinals to the exports that have none, as link.exe does: the
/// free ordinals from the lowest explicit one (or 1) up, in name order.
/// ExplicitOrdinal, if given, receives per final export whether its ordinal
/// was given (not assigned here).
void finalizeExports(std::vector<object::COFFShortExport> &Exports,
                     std::vector<bool> *ExplicitOrdinal = nullptr);

/// Adds the names of the external symbols a COFF object defines. Non-COFF
/// inputs add nothing.
Error collectDefinedSymbols(MemoryBufferRef MB, StringSet<> &Defined);

struct ExpObjectOptions {
  /// .drectve contents (lib.exe: " /DLL /OUT:x.dll" for LIBRARY, " /OUT:x.exe"
  /// for NAME); empty: no .drectve section.
  std::string Directives;
  /// Absolute path of the .def, for the .debug$S checksum and string table;
  /// empty: none.
  std::string DefPath;
  /// The tool's path, for S_ENVBLOCK "exe".
  std::string ToolPath;
  /// Per export (in the order given to writeExportsObject): ordinal given
  /// explicitly.
  std::vector<bool> ExplicitOrdinal;
};

/// Writes the exports object as lib.exe 14.51 does: a COFF object whose .edata
/// section holds the export directory, address, name pointer and ordinal
/// tables and the names, with ADDR32NB relocations against the exported
/// (undefined) symbols; a .debug$S section (S_OBJNAME, S_COMPILE3,
/// S_ENVBLOCK, one S_EXPORT per export; the .def checksum); the @comp.id and
/// @feat.00 symbols; and a .drectve section when Opts.Directives is set. An
/// export's symbol is its SymbolName, else (x86) its Name with a leading '_'
/// unless it starts with '?' or '@'. Its import symbol (S_EXPORT order) is
/// ImportName, else derived the same way from its entry name.
Error writeExportsObject(StringRef Path, StringRef DllName,
                         ArrayRef<object::COFFShortExport> Exports,
                         COFF::MachineTypes Machine,
                         const ExpObjectOptions &Opts = {});

} // namespace libimplib
} // namespace llvm

#endif
