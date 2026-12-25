//===- COFFImportFile.h - COFF short import file implementation -*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// COFF short import file is a special kind of file which contains
// only symbol names for DLL-exported symbols. This class implements
// exporting of Symbols to create libraries and a SymbolicFile
// interface for the file type.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_OBJECT_COFFIMPORTFILE_H
#define LLVM_OBJECT_COFFIMPORTFILE_H

#include "llvm/ADT/ArrayRef.h"
#include "llvm/IR/Mangler.h"
#include "llvm/Object/COFF.h"
#include "llvm/Object/ObjectFile.h"
#include "llvm/Object/SymbolicFile.h"
#include "llvm/Support/Compiler.h"
#include "llvm/Support/MemoryBufferRef.h"
#include "llvm/Support/raw_ostream.h"
#include <optional>

namespace llvm {
namespace object {

constexpr std::string_view ImportDescriptorPrefix = "__IMPORT_DESCRIPTOR_";
constexpr std::string_view NullImportDescriptorSymbolName =
    "__NULL_IMPORT_DESCRIPTOR";
constexpr std::string_view NullThunkDataPrefix = "\x7f";
constexpr std::string_view NullThunkDataSuffix = "_NULL_THUNK_DATA";

class LLVM_ABI COFFImportFile : public SymbolicFile {
private:
  enum SymbolIndex { ImpSymbol, ThunkSymbol, ECAuxSymbol, ECThunkSymbol };

public:
  COFFImportFile(MemoryBufferRef Source)
      : SymbolicFile(ID_COFFImportFile, Source) {}

  static bool classof(Binary const *V) { return V->isCOFFImportFile(); }

  void moveSymbolNext(DataRefImpl &Symb) const override { ++Symb.p; }

  Error printSymbolName(raw_ostream &OS, DataRefImpl Symb) const override;

  Expected<uint32_t> getSymbolFlags(DataRefImpl Symb) const override {
    return SymbolRef::SF_Global;
  }

  basic_symbol_iterator symbol_begin() const override {
    return BasicSymbolRef(DataRefImpl(), this);
  }

  basic_symbol_iterator symbol_end() const override {
    DataRefImpl Symb;
    if (isData())
      Symb.p = ImpSymbol + 1;
    else if (COFF::isArm64EC(getMachine()))
      Symb.p = ECThunkSymbol + 1;
    else
      Symb.p = ThunkSymbol + 1;
    return BasicSymbolRef(Symb, this);
  }

  bool is64Bit() const override { return false; }

  const coff_import_header *getCOFFImportHeader() const {
    return reinterpret_cast<const object::coff_import_header *>(
        Data.getBufferStart());
  }

  uint16_t getMachine() const { return getCOFFImportHeader()->Machine; }

  StringRef getFileFormatName() const;
  StringRef getExportName() const;

private:
  bool isData() const {
    return getCOFFImportHeader()->getType() == COFF::IMPORT_DATA;
  }
};

struct COFFShortExport {
  /// The name of the export as specified in the .def file or on the command
  /// line, i.e. "foo" in "/EXPORT:foo", and "bar" in "/EXPORT:foo=bar". This
  /// may lack mangling, such as underscore prefixing and stdcall suffixing.
  std::string Name;

  /// The external, exported name. Only non-empty when export renaming is in
  /// effect, i.e. "foo" in "/EXPORT:foo=bar".
  std::string ExtName;

  /// The real, mangled symbol name from the object file. Given
  /// "/export:foo=bar", this could be "_bar@8" if bar is stdcall.
  std::string SymbolName;

  /// Creates an import library entry that imports from a DLL export with a
  /// different name. This is the name of the DLL export that should be
  /// referenced when linking against this import library entry. In a .def
  /// file, this is "baz" in "EXPORTS\nfoo = bar == baz".
  std::string ImportName;

  /// Specifies EXPORTAS name. In a .def file, this is "bar" in
  /// "EXPORTS\nfoo EXPORTAS bar".
  std::string ExportAs;

  uint16_t Ordinal = 0;

  /// The hint of a named import (the export's index in the DLL's name table).
  /// Only written with a COFFImportLibraryStyle.
  uint16_t Hint = 0;

  /// The name type of a named import when the writer must not derive it
  /// (lib.exe /DEF on x86: '_' + name, IMPORT_NAME_NOPREFIX).
  std::optional<COFF::ImportNameType> NameType;

  bool Noname = false;
  bool Data = false;
  bool Private = false;
  bool Constant = false;

  friend bool operator==(const COFFShortExport &L, const COFFShortExport &R) {
    return L.Name == R.Name && L.ExtName == R.ExtName &&
            L.Ordinal == R.Ordinal && L.Noname == R.Noname &&
            L.Data == R.Data && L.Private == R.Private;
  }

  friend bool operator!=(const COFFShortExport &L, const COFFShortExport &R) {
    return !(L == R);
  }
};

/// The layout link.exe gives an import library, which lld-link writes outside
/// MinGW mode. Its objects begin with a .debug$S section naming the DLL and
/// the linker (S_OBJNAME, S_COMPILE2), carry @comp.id and the measured section
/// symbols, and its short imports carry hints and a content hash as time
/// stamp. Exports are given in the order the linker met them: that order
/// numbers the members in the linker members, while the members are laid out
/// sorted by name. See writeImportLibrary.
struct COFFImportLibraryStyle {
  /// The linker name in the S_COMPILE2 records.
  std::string Identity;
  /// Major, minor and build version in the S_COMPILE2 records.
  uint16_t Version[3] = {0, 0, 0};
  /// The value of @comp.id.
  uint32_t CompId = 0;
  /// The time stamp of every member and the date of every archive header.
  /// lib.exe /DEF writes the current time (14.51, measured). Without a value:
  /// a content hash and date -1, what link.exe /DLL always writes and lib.exe
  /// /DEF writes under /Brepro.
  std::optional<uint32_t> TimeStamp;
};

/// The link.exe version lld-link and llvm-lib write in their import files.
inline constexpr uint16_t OpenRTLinkVersion[4] = {14, 51, 36260, 0};
/// The linker name lld-link and llvm-lib write in their import files.
inline constexpr const char *OpenRTLinkIdentity = "lld-link openrt";

/// The style lld-link and llvm-lib write their import libraries in.
LLVM_ABI COFFImportLibraryStyle getOpenRTImportLibraryStyle();

/// The import rules of link.exe and lib.exe 14.51 (probed), shared by lld-link
/// and llvm-lib: an export with an ordinal written in the .def or /EXPORT is
/// imported by ordinal (an EXPORTAS name is kept), and a named import's hint
/// is the index of its name in the DLL's name table, all non-NONAME exports
/// (PRIVATE ones too) sorted bytewise. Keys[I] is the name-table key of
/// Exports[I], empty for NONAME exports. A pure ARM64EC library has hint 0.
LLVM_ABI void applyLinkImportRules(MutableArrayRef<COFFShortExport> Exports,
                                   ArrayRef<std::string> Keys, bool ZeroHints);

/// Writes a COFF import library containing entries described by the Exports
/// array.
///
/// For hybrid targets such as ARM64EC, additional native entry points can be
/// exposed using the NativeExports parameter. When NativeExports is used, the
/// output import library will expose these native ARM64 imports alongside the
/// entries described in the Exports array. Such a library can be used for
/// linking both ARM64EC and pure ARM64 objects, and the linker will pick only
/// the exports relevant to the target platform. For non-hybrid targets,
/// the NativeExports parameter should not be used.
LLVM_ABI Error writeImportLibrary(
    StringRef ImportName, StringRef Path, ArrayRef<COFFShortExport> Exports,
    COFF::MachineTypes Machine, bool MinGW,
    ArrayRef<COFFShortExport> NativeExports = {},
    const COFFImportLibraryStyle *Style = nullptr);

} // namespace object
} // namespace llvm

#endif
