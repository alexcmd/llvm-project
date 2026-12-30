//===- LibImplib.cpp - link /LIB /DEF import library from objects ---------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "LibImplib.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/StringSet.h"
#include "llvm/BinaryFormat/Magic.h"
#include "llvm/Demangle/Demangle.h"
#include "llvm/IR/Mangler.h"
#include "llvm/Object/COFF.h"
#include "llvm/Object/COFFExportFile.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/FileOutputBuffer.h"
#include "llvm/Support/StringSaver.h"
#include "llvm/Support/raw_ostream.h"
#include <algorithm>
#include <cstdlib>
#include <string>
#include <tuple>

using namespace llvm;
using namespace llvm::object;

static Error specError(StringRef Spec) {
  return createStringError(inconvertibleErrorCode(),
                           "invalid /EXPORT: '" + Spec + "'");
}

Error libimplib::parseExportSpec(StringRef Spec, COFFShortExport &E) {
  E = COFFShortExport();
  auto [Names, Rest] = Spec.split(',');
  auto [Entry, Internal] = Names.split('=');
  if (Entry.empty())
    return specError(Spec);
  if (!Internal.empty()) {
    E.Name = Internal.str();
    E.ExtName = Entry.str();
  } else {
    E.Name = Entry.str();
  }
  while (!Rest.empty()) {
    StringRef Tok;
    std::tie(Tok, Rest) = Rest.split(',');
    if (Tok.equals_insensitive("NONAME")) {
      E.Noname = true;
    } else if (Tok.equals_insensitive("DATA")) {
      E.Data = true;
    } else if (Tok.equals_insensitive("CONSTANT")) {
      E.Constant = true;
    } else if (Tok.equals_insensitive("PRIVATE")) {
      E.Private = true;
    } else if (Tok.starts_with("@")) {
      unsigned Ord;
      if (Tok.drop_front().getAsInteger(0, Ord) || Ord == 0 || Ord > 0xFFFF)
        return specError(Spec);
      E.Ordinal = Ord;
    } else {
      return specError(Spec);
    }
  }
  return Error::success();
}

Error libimplib::collectDirectiveExports(
    MemoryBufferRef MB, std::vector<COFFShortExport> &Exports) {
  if (identify_magic(MB.getBuffer()) != file_magic::coff_object)
    return Error::success();
  Expected<std::unique_ptr<COFFObjectFile>> Obj =
      COFFObjectFile::create(MB);
  if (!Obj)
    return Obj.takeError();
  BumpPtrAllocator Alloc;
  StringSaver Saver(Alloc);
  for (const SectionRef &S : (*Obj)->sections()) {
    Expected<StringRef> Name = S.getName();
    if (!Name)
      return Name.takeError();
    if (*Name != ".drectve")
      continue;
    Expected<StringRef> Data = S.getContents();
    if (!Data)
      return Data.takeError();
    StringRef D = *Data;
    // A UTF-8 BOM may start the section.
    D.consume_front("\xEF\xBB\xBF");
    SmallVector<const char *, 16> Toks;
    cl::TokenizeWindowsCommandLine(D, Saver, Toks);
    for (StringRef T : Toks) {
      if (T.size() < 8 || !(T[0] == '/' || T[0] == '-') ||
          !T.substr(1, 7).equals_insensitive("export:"))
        continue;
      COFFShortExport E;
      if (Error Err = parseExportSpec(T.substr(8), E))
        return Err;
      Exports.push_back(std::move(E));
    }
  }
  return Error::success();
}

static StringRef entryName(const COFFShortExport &E) {
  return E.ExtName.empty() ? StringRef(E.Name) : StringRef(E.ExtName);
}

void libimplib::prepareLinkImports(std::vector<COFFShortExport> &Exports,
                                   COFF::MachineTypes Machine, bool DefOnly,
                                   bool ZeroHints, const StringSet<> *AsWritten) {
  bool X86 = Machine == COFF::IMAGE_FILE_MACHINE_I386;
  StringSet<> Seen;
  std::vector<COFFShortExport> Out;
  std::vector<std::string> Keys;
  for (COFFShortExport &E : Exports) {
    // lib.exe 14.51 (measured): with objects an x86 .def entry "n" imports "_n", unless an object defines "n".
    if (!DefOnly && X86 && AsWritten && !AsWritten->count(entryName(E)) &&
        !entryName(E).starts_with("_"))
      decorateLinkExport(E, Machine);
    std::string Entry = entryName(E).str();
    if (!Seen.insert(Entry).second)
      continue;
    // The key in the DLL's name table: the EXPORTAS name, else the entry
    // name as exported (x86: without the '_' an undecorated name got; as
    // lld-link's fixupExports), on ARM64EC the internal name of code.
    std::string Key;
    if (!E.ExportAs.empty()) {
      Key = E.ExportAs;
    } else {
      Key = Entry;
      if (!DefOnly && X86 && StringRef(Key).starts_with("_") &&
          !StringRef(Key).contains('@'))
        Key.erase(0, 1);
      if (COFF::isArm64EC(Machine) && !E.Data && !E.Constant)
        if (std::optional<std::string> M = getArm64ECMangledFunctionName(Key))
          Key = *M;
    }
    if (E.Noname)
      Key.clear();
    StringRef Ent(Entry);
    // lib.exe 14.51 (measured): with objects "a=b" imports a; b is only checked.
    bool LateImport = false;
    if (!DefOnly && !E.ExtName.empty() && !Ent.empty() && !Ent.contains('.') &&
        !Ent.starts_with(".") && !Ent.starts_with("?") &&
        !Ent.starts_with("@") && !Ent.contains('@')) {
      // A decorated b ("z=sf@8", "z=?f@@YAXXZ"): the import is "z" by name, and it comes last.
      LateImport = StringRef(E.Name).starts_with("?") ||
                   StringRef(E.Name).starts_with("@") ||
                   StringRef(E.Name).contains('@');
      E.Name = Entry;
      E.ExtName.clear();
      E.SymbolName.clear();
      if (LateImport) {
        E.Name = StringRef(Entry).drop_front(
                     StringRef(Entry).starts_with("_") ? 1 : 0)
                     .str();
        E.NameType = COFF::IMPORT_NAME;
        Key = std::string(1, '\x7e') + Key;
      }
    }
    if (DefOnly && E.ImportName.empty()) {
      E.Name = Entry;
      E.ExtName.clear();
      E.SymbolName.clear();
      if (X86 && !Entry.empty() && Entry[0] != '?' && Entry[0] != '@') {
        E.Name = "_" + Entry;
        E.NameType = COFF::IMPORT_NAME_NOPREFIX;
      }
    }
    Out.push_back(std::move(E));
    Keys.push_back(std::move(Key));
  }
  applyLinkImportRules(Out, Keys, ZeroHints);
  Exports = std::move(Out);
}

static bool isDecoratedName(StringRef S) {
  return S.starts_with("@") || S.starts_with("?") || S.contains('@');
}

void libimplib::decorateLinkExport(COFFShortExport &E,
                                   COFF::MachineTypes Machine) {
  if (Machine != COFF::IMAGE_FILE_MACHINE_I386)
    return;
  // A name that starts with "_" is the symbol as the option or directive gives it (lib.exe 14.51, measured: /EXPORT:_cf names _cf).
  if (!StringRef(E.Name).starts_with("_") && !isDecoratedName(E.Name) &&
      (E.ExtName.empty() || !StringRef(E.Name).contains('.')))
    E.Name = "_" + E.Name;
  if (!E.ExtName.empty() && !isDecoratedName(E.ExtName))
    E.ExtName = "_" + E.ExtName;
}

static bool isForwarder(const COFFShortExport &E) {
  return !E.ExtName.empty() && StringRef(E.Name).contains('.');
}

// The name in the DLL's name table, as lld-link's fixupExports gives it
// (IgnoreExportAs: the name an EXPORTAS export is laid out by). AsWritten:
// x86 names are not decorated (a .def without objects).
static std::string linkExportName(const COFFShortExport &E,
                                  COFF::MachineTypes Machine,
                                  bool IgnoreExportAs = false,
                                  bool AsWritten = false) {
  if (!E.ExportAs.empty() && !IgnoreExportAs)
    return E.ExportAs;
  StringRef Sym = entryName(E);
  if (!AsWritten && Machine == COFF::IMAGE_FILE_MACHINE_I386 &&
      Sym.starts_with("_") && !Sym.contains('@'))
    return Sym.drop_front().str();
  if (COFF::isArm64EC(Machine) && !E.Data && !E.Constant)
    if (std::optional<std::string> D = getArm64ECDemangledFunctionName(Sym))
      return *D;
  return Sym.str();
}

bool libimplib::collectDefinedSymbols(MemoryBufferRef MB,
                                      StringSet<> &Defined) {
  if (identify_magic(MB.getBuffer()) != file_magic::coff_object)
    return false;
  Expected<std::unique_ptr<COFFObjectFile>> Obj = COFFObjectFile::create(MB);
  if (!Obj) {
    consumeError(Obj.takeError());
    return false;
  }
  for (const SymbolRef &S : (*Obj)->symbols()) {
    COFFSymbolRef C = (*Obj)->getCOFFSymbol(S);
    if (!(C.isExternal() && !C.isUndefined()) && !C.isWeakExternal())
      continue;
    Expected<StringRef> Name = (*Obj)->getSymbolName(C);
    if (!Name) {
      consumeError(Name.takeError());
      continue;
    }
    Defined.insert(*Name);
  }
  return true;
}

unsigned libimplib::reportUnresolvedExports(ArrayRef<COFFShortExport> Exports,
                                            ArrayRef<ExportOrigin> Origins,
                                            const StringSet<> &Defined,
                                            COFF::MachineTypes Machine,
                                            StringRef DefPath, LibDiag &Diag) {
  bool X86 = Machine == COFF::IMAGE_FILE_MACHINE_I386;
  // x86: "_f@8" and "@f@8" also define "_f" and "@f".
  StringSet<> Undecorated;
  if (X86)
    for (const auto &D : Defined) {
      StringRef N = D.getKey();
      size_t At = N.rfind('@');
      if (At != StringRef::npos && At > 1 &&
          (N.starts_with("_") || N.starts_with("@")))
        Undecorated.insert(N.substr(0, At));
    }
  StringSet<> Seen;
  std::vector<std::tuple<std::string, StringRef, std::string>> Lines;
  for (size_t I = 0; I != Exports.size(); ++I) {
    const COFFShortExport &E = Exports[I];
    if (!Seen.insert(entryName(E)).second)
      continue;
    // lib.exe 14.51 (measured): a forwarder "x=dll.f" reports "f"; names with a leading "?" or "@" are not checked.
    if (isForwarder(E)) {
      StringRef F = StringRef(E.Name).rsplit('.').second;
      if (Defined.count(F) || Defined.count("_" + F.str()))
        continue;
      Lines.emplace_back(entryName(E).str(), DefPath, F.str());
      continue;
    }
    if (Origins[I] == ExportOrigin::Directive)
      continue;
    StringRef N = E.Name;
    StringRef W = N;
    if (X86 && W.starts_with("_") && !W.contains('@'))
      W = W.drop_front();
    if (N.starts_with("?") || N.starts_with("@"))
      continue;
    if (W.contains('@') && !W.starts_with("?"))
      continue;
    if (Defined.count(N) || Defined.count(W))
      continue;
    // lib.exe 14.51 (measured): an x86 object's "_n" defines a .def entry "n".
    if (X86 && Defined.count("_" + N.str()))
      continue;
    if (X86 && (Undecorated.count(N) || Undecorated.count(("_" + N).str()) ||
                Undecorated.count(("@" + W).str())))
      continue;
    // lib.exe 14.51 (measured): the lines come in ASCII order of the name as written, an /EXPORT option's name as written.
    StringRef Key = entryName(E);
    if (X86 && Origins[I] == ExportOrigin::Def && Key.starts_with("_"))
      Key = Key.drop_front();
    Lines.emplace_back(
        Key.str(), Origins[I] == ExportOrigin::Def ? DefPath : StringRef("LINK"),
        Origins[I] == ExportOrigin::Option ? N.str() : W.str());
  }
  llvm::stable_sort(Lines, [](const auto &A, const auto &B) {
    return std::get<0>(A) < std::get<0>(B);
  });
  for (const auto &[Key, Where, Symbol] : Lines)
    Diag.error(2001, "unresolved external symbol " + Symbol, Where);
  return Lines.size();
}

// As lld::coff::linkSymbolName.
std::string libimplib::linkSymbolName(StringRef Name) {
  StringRef Mangled = Name;
  bool Imp = Mangled.consume_front("__imp_");
  if (!Mangled.starts_with("?"))
    return Name.str();
  char *Buf = microsoftDemangle(Mangled, nullptr, nullptr, MSDF_UndnameCompat);
  if (!Buf)
    return Name.str();
  std::string S = "\"";
  if (Imp)
    S += "__declspec(dllimport) ";
  S += Buf;
  std::free(Buf);
  return S + "\" (" + Name.str() + ")";
}

static std::string defOnlySymbol(StringRef Name, COFF::MachineTypes Machine) {
  if (Machine == COFF::IMAGE_FILE_MACHINE_I386 && !Name.empty() &&
      !Name.starts_with("?") && !Name.starts_with("@"))
    return ("_" + Name).str();
  return Name.str();
}

// lib.exe 14.51 (measured): with objects an x86 export names the symbol "_n", unless an object defines "n" as written.
static std::string expSymbol(StringRef Name, COFF::MachineTypes Machine,
                             const StringSet<> *AsWritten) {
  if (Machine == COFF::IMAGE_FILE_MACHINE_I386 && AsWritten &&
      !AsWritten->count(Name) && !Name.empty() && !Name.starts_with("_") &&
      !Name.starts_with("?") && !Name.starts_with("@") && !Name.contains('@'))
    return ("_" + Name).str();
  return Name.str();
}

static std::vector<COFFExpExport>
toExpExports(ArrayRef<COFFShortExport> Exports, COFF::MachineTypes Machine,
             bool DefOnly, const StringSet<> *AsWritten) {
  StringSet<> Seen;
  std::vector<COFFExpExport> Out;
  for (const COFFShortExport &E : Exports) {
    COFFExpExport X;
    X.ExportName = linkExportName(E, Machine, false, DefOnly);
    if (!Seen.insert(X.ExportName).second)
      continue;
    if (!E.ExportAs.empty()) {
      std::string L = linkExportName(E, Machine, true, DefOnly);
      if (L != X.ExportName)
        X.LayoutName = std::move(L);
    }
    if (isForwarder(E)) {
      X.ForwardTo = E.Name;
      X.ForwarderSymbol =
          DefOnly ? defOnlySymbol(E.ExtName, Machine) : E.ExtName;
      X.SymbolName = X.ForwarderSymbol;
    } else {
      X.SymbolName = DefOnly ? defOnlySymbol(E.Name, Machine)
                            : expSymbol(E.Name, Machine, AsWritten);
    }
    X.Ordinal = E.Ordinal;
    X.Noname = E.Noname;
    X.Data = E.Data;
    X.Constant = E.Constant;
    X.Private = E.Private;
    Out.push_back(std::move(X));
  }
  // lib.exe 14.51 (measured) orders the exports of an x86 library by the name without its leading underscore; x64 keeps it.
  const bool X86 = Machine == COFF::IMAGE_FILE_MACHINE_I386;
  auto sortKey = [X86](const COFFExpExport &X) {
    return StringRef(X.ExportName).drop_front(
        X86 && StringRef(X.ExportName).starts_with("_") ? 1 : 0);
  };
  llvm::stable_sort(Out, [sortKey](const COFFExpExport &A,
                                   const COFFExpExport &B) {
    return sortKey(A) < sortKey(B);
  });
  return Out;
}

Error libimplib::writeLinkExportFile(StringRef Path, StringRef DllName,
                                     ArrayRef<COFFShortExport> Exports,
                                     ArrayRef<COFFShortExport> NativeExports,
                                     COFF::MachineTypes Machine, bool DefOnly,
                                     StringRef DefFile, StringRef Directives,
                                     StringRef Argv0, uint32_t TimeStamp,
                                     const StringSet<> *AsWritten) {
  std::vector<COFFExpExport> X =
      toExpExports(Exports, Machine, DefOnly, AsWritten);
  const bool WithObjects = !DefOnly;
  if (Error E = assignCOFFExportOrdinals(X, COFF::isArm64EC(Machine), Machine,
                                         WithObjects))
    return E;
  std::vector<COFFExpExport> N =
      toExpExports(NativeExports, COFF::IMAGE_FILE_MACHINE_ARM64, DefOnly,
                   nullptr);
  if (Error E = assignCOFFExportOrdinals(N, /*EC=*/false))
    return E;
  COFFExpFileInfo Info;
  Info.Argv0 = Argv0.str();
  Info.DefFile = DefFile.str();
  Info.Directives = Directives.str();
  Info.TimeStamp = TimeStamp;
  Info.LinkDefObjects = WithObjects;
  return writeCOFFExportFile(Path, DllName, X, N, Machine, Info);
}
