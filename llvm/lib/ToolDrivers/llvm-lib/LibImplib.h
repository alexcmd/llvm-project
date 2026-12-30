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

#include "LibDiag.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/ADT/StringSet.h"
#include "llvm/BinaryFormat/COFF.h"
#include "llvm/Object/COFFImportFile.h"
#include "llvm/Support/Error.h"
#include "llvm/Support/MemoryBufferRef.h"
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

/// Makes Exports the import library lib.exe 14.51 writes (probed, F224): in
/// the order met, first of an entry name wins, then applyLinkImportRules
/// (explicit ordinal -> import by ordinal, hint = name-table index, pure
/// ARM64EC hint 0). DefOnly: a .def without objects, parsed without x86
/// underscores; the entry name is imported ('=internal' does not matter) and
/// on x86 a name not starting with '?' or '@' becomes '_' + name with
/// IMPORT_NAME_NOPREFIX.
void prepareLinkImports(std::vector<object::COFFShortExport> &Exports,
                        COFF::MachineTypes Machine, bool DefOnly,
                        bool ZeroHints,
                        const llvm::StringSet<> *AsWritten = nullptr);

/// x86, link /LIB semantics: decorates an /EXPORT or directive export as the
/// .def parser does with underscores (a name that is not decorated gets '_').
void decorateLinkExport(object::COFFShortExport &E, COFF::MachineTypes Machine);

/// Where link /LIB met an export.
enum class ExportOrigin { Def, Option, Directive };

/// Adds the symbols a COFF object defines (external, common, weak) to
/// Defined. Returns false if MB is not a COFF object.
bool collectDefinedSymbols(MemoryBufferRef MB, StringSet<> &Defined);

/// lib.exe 14.51 /DEF with objects (probed, F224): an export from the .def or
/// an /EXPORT option whose symbol no object defines stops the run before any
/// file is written; per export, in export-name order, with its internal name
///   t.def : error LNK2001: unresolved external symbol nope1
///   LINK : error LNK2001: unresolved external symbol nope4
/// Directive exports, forwarders and names with '@' are not checked; on x86
/// an undecorated name also matches its stdcall/fastcall definition and a
/// '_' name the C symbol. Exports are decorated (x86) and in the order met;
/// Origins is parallel to them. Returns the number of unresolved exports.
unsigned reportUnresolvedExports(ArrayRef<object::COFFShortExport> Exports,
                                 ArrayRef<ExportOrigin> Origins,
                                 const StringSet<> &Defined,
                                 COFF::MachineTypes Machine, StringRef DefPath,
                                 LibDiag &Diag);

/// A symbol in a message, a C++ name demangled as link.exe does it:
///   "int __cdecl f(void)" (?f@@YAHXZ)
std::string linkSymbolName(StringRef Name);

/// Writes the export file beside the import library as lib.exe 14.51 does,
/// with the writer lld-link uses (llvm/Object/COFFExportFile.h): the exports
/// (decorated on x86, in the order met; the first of an export name wins)
/// sorted by export name and numbered as link.exe numbers them, the $N
/// labels named after the ordinals; ARM64EC: also <stem>.a64n.exp with the
/// native exports. DefOnly: a .def without objects, names as written; on
/// x86 the internal names get '_' unless they start with '?' or '@' (lib.exe
/// 14.51, probed: "s1@8" -> "_s1@8"). Directives: getCOFFExpDirectives.
/// TimeStamp: the time, or FFFFFFFF under /Brepro.
Error writeLinkExportFile(StringRef Path, StringRef DllName,
                          ArrayRef<object::COFFShortExport> Exports,
                          ArrayRef<object::COFFShortExport> NativeExports,
                          COFF::MachineTypes Machine, bool DefOnly,
                          StringRef DefFile, StringRef Directives,
                          StringRef Argv0, uint32_t TimeStamp,
                          const llvm::StringSet<> *AsWritten = nullptr);

} // namespace libimplib
} // namespace llvm

#endif
