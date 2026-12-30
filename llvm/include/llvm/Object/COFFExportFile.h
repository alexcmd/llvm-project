//===- COFFExportFile.h - link.exe-style export (.exp) files ----*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The export file written beside an import library, in the layout link.exe
// and lib.exe 14.51 write; shared by lld-link and llvm-lib. See
// COFFExportFile.cpp for the layout.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_OBJECT_COFFEXPORTFILE_H
#define LLVM_OBJECT_COFFEXPORTFILE_H

#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/BinaryFormat/COFF.h"
#include "llvm/Object/COFFModuleDefinition.h"
#include "llvm/Support/Compiler.h"
#include "llvm/Support/Error.h"
#include <string>

namespace llvm {
namespace object {

/// One export of an export file.
struct COFFExpExport {
  /// The name in the DLL's name table.
  std::string ExportName;
  /// The name the export is laid out and numbered by when it is not
  /// ExportName (an EXPORTAS export: its own name); empty otherwise.
  std::string LayoutName;
  /// The internal symbol (as the object files name it); on ARM64EC a code
  /// export's internal name is mangled by the writer.
  std::string SymbolName;
  /// A forwarder's target ("dll.name"); empty otherwise.
  std::string ForwardTo;
  /// The name of a forwarder's static symbol.
  std::string ForwarderSymbol;
  uint16_t Ordinal = 0;
  bool ExplicitOrdinal = false;
  bool Noname = false;
  bool Data = false;
  bool Constant = false;
  bool Private = false;
};

/// What the export file records about the link.
struct COFFExpFileInfo {
  /// argv[0] of the tool (S_ENVBLOCK names its executable).
  std::string Argv0;
  /// The .def file as given (its SHA-256 and full path are recorded), or empty.
  std::string DefFile;
  /// The .drectve of the export file (after the UTF-8 BOM), from the .def's
  /// statements (getCOFFExpDirectives); none if empty.
  std::string Directives;
  /// The time stamp of the file and of its export directory: FFFFFFFF as
  /// link.exe /DLL always writes and lib.exe /DEF writes under /Brepro;
  /// lib.exe /DEF writes the current time without it (14.51, measured).
  uint32_t TimeStamp = 0xFFFFFFFF;
  // lib.exe /DEF with objects on x86 orders "a=b" with a decorated b last (14.51, measured).
  bool LinkDefObjects = false;
};

/// The directives link.exe and lib.exe 14.51 put in the export file for a
/// .def (probed, F224): " /DLL" (LIBRARY), " /OUT:name" (LIBRARY or NAME,
/// quoted with a space), " /BASE:0x<hex>", " /STACK:r[,c]", " /HEAP:r[,c]",
/// " /VERSION:major.minor".
LLVM_ABI std::string getCOFFExpDirectives(const COFFModuleDefinition &Def);

/// Assigns the ordinals link.exe and lib.exe 14.51 give exports without one
/// (probed): the lowest explicit ordinal is the base (1 without one); the
/// other exports, in name order (LayoutName; on ARM64EC the internal names of
/// code exports), take the lowest free ordinals from the base up. Sets
/// ExplicitOrdinal.
LLVM_ABI Error assignCOFFExportOrdinals(MutableArrayRef<COFFExpExport> Exports,
                                        bool EC,
                                        COFF::MachineTypes Machine = COFF::
                                            IMAGE_FILE_MACHINE_AMD64,
                                        bool LinkDefObjects = false);

/// Writes Path (and on ARM64EC / ARM64X also Path with the extension
/// .a64n.exp, the native exports) as link.exe 14.51 does. Exports and
/// NativeExports are in name order and numbered.
LLVM_ABI Error writeCOFFExportFile(StringRef Path, StringRef DllName,
                                   ArrayRef<COFFExpExport> Exports,
                                   ArrayRef<COFFExpExport> NativeExports,
                                   COFF::MachineTypes Machine,
                                   const COFFExpFileInfo &Info);

} // namespace object
} // namespace llvm

#endif
