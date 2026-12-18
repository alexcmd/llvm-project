//===- LibImplib.cpp - link /LIB /DEF import library from objects ---------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "LibImplib.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/ADT/StringSet.h"
#include "llvm/BinaryFormat/Magic.h"
#include "llvm/Object/COFF.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/FileOutputBuffer.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/SHA256.h"
#include "llvm/Support/StringSaver.h"
#include <algorithm>
#include <array>
#include <string>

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

Error libimplib::collectDefinedSymbols(MemoryBufferRef MB,
                                      StringSet<> &Defined) {
  if (identify_magic(MB.getBuffer()) != file_magic::coff_object)
    return Error::success();
  Expected<std::unique_ptr<COFFObjectFile>> Obj = COFFObjectFile::create(MB);
  if (!Obj)
    return Obj.takeError();
  for (const SymbolRef &S : (*Obj)->symbols()) {
    COFFSymbolRef CS = (*Obj)->getCOFFSymbol(S);
    if (!CS.isExternal() || CS.isUndefined() || CS.isWeakExternal())
      continue;
    Expected<StringRef> Name = (*Obj)->getSymbolName(CS);
    if (!Name)
      return Name.takeError();
    Defined.insert(*Name);
  }
  return Error::success();
}

static StringRef entryName(const COFFShortExport &E) {
  return E.ExtName.empty() ? StringRef(E.Name) : StringRef(E.ExtName);
}

void libimplib::finalizeExports(std::vector<COFFShortExport> &Exports,
                                std::vector<bool> *ExplicitOrdinal) {
  StringSet<> Seen;
  std::vector<COFFShortExport> Out;
  for (COFFShortExport &E : Exports)
    if (Seen.insert(entryName(E)).second)
      Out.push_back(std::move(E));
  llvm::stable_sort(Out, [](const COFFShortExport &A,
                            const COFFShortExport &B) {
    return entryName(A) < entryName(B);
  });
  if (ExplicitOrdinal) {
    ExplicitOrdinal->clear();
    for (const COFFShortExport &E : Out)
      ExplicitOrdinal->push_back(E.Ordinal != 0);
  }
  // lib.exe / link.exe 14.51 (observed): the ordinal base is the lowest
  // explicit ordinal, or 1; the other exports take the free ordinals from the
  // base up, in entry name order.
  uint32_t Base = 0;
  DenseSet<uint32_t> Used;
  for (const COFFShortExport &E : Out)
    if (E.Ordinal) {
      Base = Base ? std::min<uint32_t>(Base, E.Ordinal) : E.Ordinal;
      Used.insert(E.Ordinal);
    }
  uint32_t Next = Base ? Base : 1;
  for (COFFShortExport &E : Out)
    if (E.Ordinal == 0) {
      while (Used.contains(Next))
        ++Next;
      E.Ordinal = Next++;
    }
  Exports = std::move(Out);
}

namespace {
// Little COFF object writer for the exports object.
struct ExpWriter {
  struct Sym {
    std::string Name;
    uint32_t Value;
    int16_t Section; // 1 = .edata, 2 = .debug$S, 0 = undefined, -1 = absolute
    uint8_t Class;
  };
  struct Reloc {
    uint32_t Offset;
    uint32_t Symbol;
  };
  std::vector<uint8_t> Data;
  std::vector<Sym> Syms;
  std::vector<Reloc> Relocs;

  uint32_t addSym(StringRef Name, uint32_t Value, int16_t Section,
                  uint8_t Class) {
    Syms.push_back({Name.str(), Value, Section, Class});
    return Syms.size() - 1;
  }
  void put32(uint32_t Off, uint32_t V) {
    support::endian::write32le(Data.data() + Off, V);
  }
  void put16(uint32_t Off, uint16_t V) {
    support::endian::write16le(Data.data() + Off, V);
  }
  uint32_t addString(StringRef S) {
    uint32_t Off = Data.size();
    Data.insert(Data.end(), S.begin(), S.end());
    Data.push_back(0);
    return Off;
  }
};

// Byte buffer for the CodeView records of .debug$S.
struct CVBuf {
  std::vector<uint8_t> B;
  void u8(uint8_t V) { B.push_back(V); }
  void u16(uint16_t V) {
    u8(V & 0xFF);
    u8(V >> 8);
  }
  void u32(uint32_t V) {
    u16(V & 0xFFFF);
    u16(V >> 16);
  }
  void str(StringRef S) {
    B.insert(B.end(), S.begin(), S.end());
    u8(0);
  }
  void bytes(ArrayRef<uint8_t> A) { B.insert(B.end(), A.begin(), A.end()); }
  void align4() {
    while (B.size() % 4)
      u8(0);
  }
};
} // namespace

// The symbol an export refers to: the caller's SymbolName, else, on x86, the
// name with a leading underscore unless it starts with '?' or '@' (lib /DEF).
static std::string exportSymbol(const COFFShortExport &E, StringRef Name,
                                COFF::MachineTypes Machine) {
  if (!E.SymbolName.empty())
    return E.SymbolName;
  std::string Sym = Name.str();
  if (Machine == COFF::IMAGE_FILE_MACHINE_I386 && !Sym.empty() &&
      Sym[0] != '?' && Sym[0] != '@')
    Sym = "_" + Sym;
  return Sym;
}

static bool isForwarder(const COFFShortExport &E) {
  return StringRef(E.Name).contains('.') && !E.ExtName.empty();
}

// The import member's symbol of an export: ImportName, else derived from the
// entry name as exportSymbol does.
static std::string importSymbol(const COFFShortExport &E,
                                COFF::MachineTypes Machine) {
  return E.ImportName.empty() ? exportSymbol(E, entryName(E), Machine)
                              : E.ImportName;
}

// lib.exe and link /LIB (14.51, observed) list the exports by import symbol,
// byte-wise, in the S_EXPORT records and in the symbol table.
static std::vector<size_t> importOrder(ArrayRef<COFFShortExport> Exports,
                                       COFF::MachineTypes Machine) {
  std::vector<size_t> Order(Exports.size());
  for (size_t I = 0; I != Order.size(); ++I)
    Order[I] = I;
  llvm::stable_sort(Order, [&](size_t A, size_t B) {
    return importSymbol(Exports[A], Machine) <
           importSymbol(Exports[B], Machine);
  });
  return Order;
}

static uint16_t codeViewMachine(COFF::MachineTypes Machine) {
  switch (Machine) {
  case COFF::IMAGE_FILE_MACHINE_I386:
    return 0x03; // CV_CFL_80386
  case COFF::IMAGE_FILE_MACHINE_ARMNT:
    return 0xF4; // CV_CFL_ARMNT
  case COFF::IMAGE_FILE_MACHINE_ARM64:
  case COFF::IMAGE_FILE_MACHINE_ARM64EC:
  case COFF::IMAGE_FILE_MACHINE_ARM64X:
    return 0xF6; // CV_CFL_ARM64
  default:
    return 0xD0; // CV_CFL_X64
  }
}

// lib.exe's .debug$S of a .exp (14.51, observed): one symbols subsection
// with S_OBJNAME (the .exp path as written), S_COMPILE3 (language LINK, the
// "exports module" flag, the machine, backend 14.51.36260), S_ENVBLOCK (cwd,
// exe) and one S_EXPORT per export (ordinal; flags 0x1 CONSTANT, 0x2 DATA,
// 0x4 PRIVATE, 0x8 NONAME, 0x10 explicit ordinal, 0x20 forwarder; the
// symbol), in import symbol order; then, with a .def, its SHA-256 checksum
// and path.
static std::vector<uint8_t>
buildDebugS(StringRef Path, ArrayRef<COFFShortExport> Exports,
            COFF::MachineTypes Machine,
            const libimplib::ExpObjectOptions &Opts) {
  CVBuf Sy;
  auto Rec = [&](uint16_t Kind, const CVBuf &Body) {
    Sy.u16(Body.B.size() + 2);
    Sy.u16(Kind);
    Sy.bytes(Body.B);
  };
  {
    CVBuf R;
    R.u32(0);
    R.str(Path);
    Rec(0x1101, R); // S_OBJNAME
  }
  {
    CVBuf R;
    R.u32(7 /*CV_CFL_LINK*/ | (1u << 19) /*exports module*/);
    R.u16(codeViewMachine(Machine));
    for (int I = 0; I != 4; ++I)
      R.u16(0); // front end version
    R.u16(14);
    R.u16(51);
    R.u16(36260);
    R.u16(0);
    R.str("LLVM Linker");
    Rec(0x113C, R); // S_COMPILE3
  }
  {
    CVBuf R;
    R.u8(0);
    SmallString<128> Cwd;
    if (sys::fs::current_path(Cwd))
      Cwd.clear();
    R.str("cwd");
    R.str(Cwd);
    R.str("exe");
    R.str(Opts.ToolPath);
    R.u8(0);
    Rec(0x113D, R); // S_ENVBLOCK
  }
  for (size_t I : importOrder(Exports, Machine)) {
    const COFFShortExport &E = Exports[I];
    uint16_t Flags = 0;
    if (E.Constant)
      Flags |= 0x1;
    if (E.Data)
      Flags |= 0x2;
    if (E.Private)
      Flags |= 0x4;
    if (E.Noname)
      Flags |= 0x8;
    if (I < Opts.ExplicitOrdinal.size() && Opts.ExplicitOrdinal[I])
      Flags |= 0x10;
    if (isForwarder(E))
      Flags |= 0x20;
    CVBuf R;
    R.u16(E.Ordinal);
    R.u16(Flags);
    R.str(isForwarder(E) ? importSymbol(E, Machine)
                         : exportSymbol(E, E.Name, Machine));
    Rec(0x1138, R); // S_EXPORT
  }

  CVBuf Out;
  Out.u32(4); // CV_SIGNATURE_C13
  Out.u32(0xF1);
  Out.u32(Sy.B.size());
  Out.bytes(Sy.B);
  if (!Opts.DefPath.empty()) {
    Out.align4();
    std::array<uint8_t, 32> Hash{};
    if (ErrorOr<std::unique_ptr<MemoryBuffer>> MB =
            MemoryBuffer::getFile(Opts.DefPath, /*IsText=*/false,
                                  /*RequiresNullTerminator=*/false))
      Hash = SHA256::hash(arrayRefFromStringRef((*MB)->getBuffer()));
    Out.u32(0xF4); // file checksums
    Out.u32(40);
    Out.u32(1); // name: offset 1 in the string table
    Out.u8(32);
    Out.u8(3); // SHA-256
    Out.bytes(Hash);
    Out.u16(0);
    Out.u32(0xF3); // string table
    Out.u32(Opts.DefPath.size() + 2);
    Out.u8(0);
    Out.str(Opts.DefPath);
  }
  return Out.B;
}

Error libimplib::writeExportsObject(StringRef Path, StringRef DllName,
                                    ArrayRef<COFFShortExport> Exports,
                                    COFF::MachineTypes Machine,
                                    const ExpObjectOptions &Opts) {
  uint16_t RelType;
  switch (Machine) {
  case COFF::IMAGE_FILE_MACHINE_I386:
    RelType = COFF::IMAGE_REL_I386_DIR32NB;
    break;
  case COFF::IMAGE_FILE_MACHINE_ARMNT:
    RelType = COFF::IMAGE_REL_ARM_ADDR32NB;
    break;
  case COFF::IMAGE_FILE_MACHINE_ARM64:
  case COFF::IMAGE_FILE_MACHINE_ARM64EC:
  case COFF::IMAGE_FILE_MACHINE_ARM64X:
    RelType = COFF::IMAGE_REL_ARM64_ADDR32NB;
    break;
  default:
    RelType = COFF::IMAGE_REL_AMD64_ADDR32NB;
    break;
  }

  uint32_t Base = 0, MaxOrd = 0;
  std::vector<const COFFShortExport *> Named;
  for (const COFFShortExport &E : Exports) {
    Base = Base ? std::min<uint32_t>(Base, E.Ordinal) : E.Ordinal;
    MaxOrd = std::max<uint32_t>(MaxOrd, E.Ordinal);
    if (!E.Noname)
      Named.push_back(&E);
  }
  if (Exports.empty())
    Base = 1;
  uint32_t NumFuncs = Exports.empty() ? 0 : MaxOrd - Base + 1;
  llvm::stable_sort(Named, [](const COFFShortExport *A,
                              const COFFShortExport *B) {
    return entryName(*A) < entryName(*B);
  });

  // Layout as link.exe: directory, address table (rgpv), name pointers
  // (rgszName), ordinals (rgwOrd), DLL name (szName), entry names ($Nxxxxx).
  // Symbols as lib.exe: @comp.id, @feat.00, the section symbols, the labels,
  // the exported (undefined) symbols. @comp.id has lib.exe's build number but
  // no product id: this is not Microsoft's linker.
  ExpWriter W;
  const uint32_t EAT = 40, NPT = EAT + 4 * NumFuncs, OT = NPT + 4 * Named.size(),
                 Str = OT + 2 * Named.size();
  W.Data.assign(Str, 0);
  W.addSym("@comp.id", 36260, -1, COFF::IMAGE_SYM_CLASS_STATIC);
  W.addSym("@feat.00", 0x810, -1, COFF::IMAGE_SYM_CLASS_STATIC);
  uint32_t SecSym = W.addSym(".edata", 0, 1, COFF::IMAGE_SYM_CLASS_STATIC);
  W.addSym(".debug$S", 0, 2, COFF::IMAGE_SYM_CLASS_STATIC);
  uint32_t NameOff = W.addString(DllName);
  uint32_t SzName = W.addSym("szName", NameOff, 1, COFF::IMAGE_SYM_CLASS_STATIC);
  uint32_t Rgpv = W.addSym("rgpv", EAT, 1, COFF::IMAGE_SYM_CLASS_STATIC);
  uint32_t RgszName =
      W.addSym("rgszName", NPT, 1, COFF::IMAGE_SYM_CLASS_STATIC);
  uint32_t RgwOrd = W.addSym("rgwOrd", OT, 1, COFF::IMAGE_SYM_CLASS_STATIC);

  W.put32(4, 0xFFFFFFFF); // TimeDateStamp (deterministic, as link writes)
  W.put32(16, Base);
  W.put32(20, NumFuncs);
  W.put32(24, Named.size());
  W.Relocs.push_back({12, SzName});
  W.Relocs.push_back({28, Rgpv});
  W.Relocs.push_back({32, RgszName});
  W.Relocs.push_back({36, RgwOrd});

  for (uint32_t I = 0; I != Named.size(); ++I) {
    const COFFShortExport *E = Named[I];
    char Label[16];
    snprintf(Label, sizeof(Label), "$N%05u", unsigned(E->Ordinal));
    uint32_t Off = W.addString(entryName(*E));
    uint32_t L = W.addSym(Label, Off, 1, COFF::IMAGE_SYM_CLASS_STATIC);
    W.Relocs.push_back({NPT + 4 * I, L});
    W.put16(OT + 2 * I, E->Ordinal - Base);
  }
  // Address table: the exported symbols (undefined here, listed in import
  // symbol order), or a forwarder string ("dll.name" internal name).
  for (size_t I : importOrder(Exports, Machine)) {
    const COFFShortExport &E = Exports[I];
    uint32_t Slot = EAT + 4 * (E.Ordinal - Base);
    if (isForwarder(E)) {
      uint32_t Off = W.addString(E.Name);
      W.put32(Slot, Off);
      W.Relocs.push_back({Slot, SecSym});
      continue;
    }
    uint32_t S = W.addSym(exportSymbol(E, E.Name, Machine), 0, 0,
                          COFF::IMAGE_SYM_CLASS_EXTERNAL);
    W.Relocs.push_back({Slot, S});
  }

  std::vector<uint8_t> DebugS = buildDebugS(Path, Exports, Machine, Opts);

  // File: header, section headers (.edata, .debug$S, then .drectve if any),
  // raw data, relocations, .debug$S and .drectve data, symbols, string table.
  // lib.exe starts the directives with a UTF-8 BOM.
  std::string Drectve;
  if (!Opts.Directives.empty())
    Drectve = "\xEF\xBB\xBF" + Opts.Directives;
  const uint16_t NumSecs = Drectve.empty() ? 2 : 3;
  const uint32_t HdrSize =
      sizeof(coff_file_header) + NumSecs * sizeof(coff_section);
  uint32_t RawSize = W.Data.size();
  uint32_t RelOff = HdrSize + RawSize;
  uint32_t DbgOff = RelOff + W.Relocs.size() * COFF::RelocationSize;
  uint32_t DrOff = DbgOff + DebugS.size();
  uint32_t SymOff = DrOff + Drectve.size();
  std::string StrTab(4, '\0');
  std::vector<uint8_t> Out(SymOff + W.Syms.size() * COFF::Symbol16Size, 0);
  using namespace support::endian;
  uint8_t *P = Out.data();
  write16le(P + 0, Machine);
  write16le(P + 2, NumSecs);
  write32le(P + 8, SymOff);
  write32le(P + 12, W.Syms.size());
  if (Machine == COFF::IMAGE_FILE_MACHINE_I386)
    write16le(P + 18, COFF::IMAGE_FILE_32BIT_MACHINE);
  uint8_t *SH = P + sizeof(coff_file_header);
  memcpy(SH, ".edata", 6);
  write32le(SH + 16, RawSize);
  write32le(SH + 20, HdrSize);
  write32le(SH + 24, RelOff);
  write16le(SH + 32, W.Relocs.size());
  write32le(SH + 36, COFF::IMAGE_SCN_CNT_INITIALIZED_DATA |
                         COFF::IMAGE_SCN_MEM_READ);
  uint8_t *DS = SH + sizeof(coff_section);
  memcpy(DS, ".debug$S", 8);
  write32le(DS + 16, DebugS.size());
  write32le(DS + 20, DbgOff);
  write32le(DS + 36, COFF::IMAGE_SCN_CNT_INITIALIZED_DATA |
                         COFF::IMAGE_SCN_ALIGN_1BYTES |
                         COFF::IMAGE_SCN_MEM_DISCARDABLE |
                         COFF::IMAGE_SCN_MEM_READ);
  memcpy(P + DbgOff, DebugS.data(), DebugS.size());
  if (!Drectve.empty()) {
    uint8_t *DH = DS + sizeof(coff_section);
    memcpy(DH, ".drectve", 8);
    write32le(DH + 16, Drectve.size());
    write32le(DH + 20, DrOff);
    write32le(DH + 36, COFF::IMAGE_SCN_LNK_INFO);
    memcpy(P + DrOff, Drectve.data(), Drectve.size());
  }
  memcpy(P + HdrSize, W.Data.data(), RawSize);
  for (size_t I = 0; I != W.Relocs.size(); ++I) {
    uint8_t *R = P + RelOff + I * COFF::RelocationSize;
    write32le(R + 0, W.Relocs[I].Offset);
    write32le(R + 4, W.Relocs[I].Symbol);
    write16le(R + 8, RelType);
  }
  for (size_t I = 0; I != W.Syms.size(); ++I) {
    uint8_t *S = P + SymOff + I * COFF::Symbol16Size;
    const ExpWriter::Sym &Y = W.Syms[I];
    if (Y.Name.size() <= COFF::NameSize) {
      memcpy(S, Y.Name.data(), Y.Name.size());
    } else {
      write32le(S + 4, StrTab.size());
      StrTab += Y.Name;
      StrTab.push_back('\0');
    }
    write32le(S + 8, Y.Value);
    write16le(S + 12, static_cast<uint16_t>(Y.Section));
    S[16] = Y.Class;
  }
  write32le(reinterpret_cast<uint8_t *>(StrTab.data()), StrTab.size());
  Out.insert(Out.end(), StrTab.begin(), StrTab.end());

  Expected<std::unique_ptr<FileOutputBuffer>> FB =
      FileOutputBuffer::create(Path, Out.size());
  if (!FB)
    return FB.takeError();
  memcpy((*FB)->getBufferStart(), Out.data(), Out.size());
  return (*FB)->commit();
}
