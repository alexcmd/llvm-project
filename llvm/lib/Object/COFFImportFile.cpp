//===- COFFImportFile.cpp - COFF short import file implementation ---------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file defines the writeImportLibrary function.
//
//===----------------------------------------------------------------------===//

#include "llvm/Object/COFFImportFile.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/ADT/Twine.h"
#include "llvm/Object/Archive.h"
#include "llvm/Object/ArchiveWriter.h"
#include "llvm/Object/COFF.h"
#include "llvm/Support/Allocator.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/Error.h"
#include "llvm/Support/ErrorHandling.h"
#include "llvm/Support/Format.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/Support/xxhash.h"

#include <cstdint>
#include <string>
#include <vector>

using namespace llvm::COFF;
using namespace llvm::object;
using namespace llvm;

namespace llvm {
namespace object {

StringRef COFFImportFile::getFileFormatName() const {
  switch (getMachine()) {
  case COFF::IMAGE_FILE_MACHINE_I386:
    return "COFF-import-file-i386";
  case COFF::IMAGE_FILE_MACHINE_AMD64:
    return "COFF-import-file-x86-64";
  case COFF::IMAGE_FILE_MACHINE_ARMNT:
    return "COFF-import-file-ARM";
  case COFF::IMAGE_FILE_MACHINE_ARM64:
    return "COFF-import-file-ARM64";
  case COFF::IMAGE_FILE_MACHINE_ARM64EC:
    return "COFF-import-file-ARM64EC";
  case COFF::IMAGE_FILE_MACHINE_ARM64X:
    return "COFF-import-file-ARM64X";
  default:
    return "COFF-import-file-<unknown arch>";
  }
}

static StringRef applyNameType(ImportNameType Type, StringRef name) {
  auto ltrim1 = [](StringRef s, StringRef chars) {
    return !s.empty() && chars.contains(s[0]) ? s.substr(1) : s;
  };

  switch (Type) {
  case IMPORT_NAME_NOPREFIX:
    name = ltrim1(name, "?@_");
    break;
  case IMPORT_NAME_UNDECORATE:
    name = ltrim1(name, "?@_");
    name = name.substr(0, name.find('@'));
    break;
  default:
    break;
  }
  return name;
}

StringRef COFFImportFile::getExportName() const {
  const coff_import_header *hdr = getCOFFImportHeader();
  StringRef name = Data.getBuffer().substr(sizeof(*hdr)).split('\0').first;

  switch (hdr->getNameType()) {
  case IMPORT_ORDINAL:
    name = "";
    break;
  case IMPORT_NAME_NOPREFIX:
  case IMPORT_NAME_UNDECORATE:
    name = applyNameType(static_cast<ImportNameType>(hdr->getNameType()), name);
    break;
  case IMPORT_NAME_EXPORTAS: {
    // Skip DLL name
    name = Data.getBuffer().substr(sizeof(*hdr) + name.size() + 1);
    name = name.split('\0').second.split('\0').first;
    break;
  }
  default:
    break;
  }

  return name;
}

Error COFFImportFile::printSymbolName(raw_ostream &OS, DataRefImpl Symb) const {
  switch (Symb.p) {
  case ImpSymbol:
    OS << "__imp_";
    break;
  case ECAuxSymbol:
    OS << "__imp_aux_";
    break;
  }
  const char *Name = Data.getBufferStart() + sizeof(coff_import_header);
  if (Symb.p != ECThunkSymbol && COFF::isArm64EC(getMachine())) {
    if (std::optional<std::string> DemangledName =
            getArm64ECDemangledFunctionName(Name)) {
      OS << StringRef(*DemangledName);
      return Error::success();
    }
  }
  OS << StringRef(Name);
  return Error::success();
}

static uint16_t getImgRelRelocation(MachineTypes Machine) {
  switch (Machine) {
  default:
    llvm_unreachable("unsupported machine");
  case IMAGE_FILE_MACHINE_AMD64:
    return IMAGE_REL_AMD64_ADDR32NB;
  case IMAGE_FILE_MACHINE_ARMNT:
    return IMAGE_REL_ARM_ADDR32NB;
  case IMAGE_FILE_MACHINE_ARM64:
  case IMAGE_FILE_MACHINE_ARM64EC:
  case IMAGE_FILE_MACHINE_ARM64X:
    return IMAGE_REL_ARM64_ADDR32NB;
  case IMAGE_FILE_MACHINE_I386:
    return IMAGE_REL_I386_DIR32NB;
  case IMAGE_FILE_MACHINE_R4000:
    return IMAGE_REL_MIPS_REFWORDNB;
  }
}

template <class T> static void append(std::vector<uint8_t> &B, const T &Data) {
  size_t S = B.size();
  B.resize(S + sizeof(T));
  memcpy(&B[S], &Data, sizeof(T));
}

static void writeStringTable(std::vector<uint8_t> &B,
                             ArrayRef<const std::string_view> Strings) {
  // The COFF string table consists of a 4-byte value which is the size of the
  // table, including the length field itself.  This value is followed by the
  // string content itself, which is an array of null-terminated C-style
  // strings.  The termination is important as they are referenced to by offset
  // by the symbol entity in the file format.

  size_t Pos = B.size();
  size_t Offset = B.size();

  // Skip over the length field, we will fill it in later as we will have
  // computed the length while emitting the string content itself.
  Pos += sizeof(uint32_t);

  for (const auto &S : Strings) {
    B.resize(Pos + S.length() + 1);
    llvm::copy(S, std::next(B.begin(), Pos));
    B[Pos + S.length()] = 0;
    Pos += S.length() + 1;
  }

  // Backfill the length of the table now that it has been computed.
  support::ulittle32_t Length(B.size() - Offset);
  support::endian::write32le(&B[Offset], Length);
}

static ImportNameType getNameType(StringRef Sym, StringRef ExtName,
                                  MachineTypes Machine, bool MinGW) {
  // A decorated stdcall function in MSVC is exported with the
  // type IMPORT_NAME, and the exported function name includes the
  // the leading underscore. In MinGW on the other hand, a decorated
  // stdcall function still omits the underscore (IMPORT_NAME_NOPREFIX).
  // See the comment in isDecorated in COFFModuleDefinition.cpp for more
  // details.
  if (ExtName.starts_with("_") && ExtName.contains('@') && !MinGW)
    return IMPORT_NAME;
  if (Sym != ExtName)
    return IMPORT_NAME_UNDECORATE;
  if (Machine == IMAGE_FILE_MACHINE_I386 && Sym.starts_with("_"))
    return IMPORT_NAME_NOPREFIX;
  return IMPORT_NAME;
}

static Expected<std::string> replace(StringRef S, StringRef From,
                                     StringRef To) {
  size_t Pos = S.find(From);

  // From and To may be mangled, but substrings in S may not.
  if (Pos == StringRef::npos && From.starts_with("_") && To.starts_with("_")) {
    From = From.substr(1);
    To = To.substr(1);
    Pos = S.find(From);
  }

  if (Pos == StringRef::npos) {
    return make_error<StringError>(
      StringRef(Twine(S + ": replacing '" + From +
        "' with '" + To + "' failed").str()), object_error::parse_failed);
  }

  return (Twine(S.substr(0, Pos)) + To + S.substr(Pos + From.size())).str();
}

namespace {
// This class constructs various small object files necessary to support linking
// symbols imported from a DLL.  The contents are pretty strictly defined and
// nearly entirely static.  The details of the structures files are defined in
// WINNT.h and the PE/COFF specification.
class ObjectFactory {
  using u16 = support::ulittle16_t;
  using u32 = support::ulittle32_t;
  MachineTypes NativeMachine;
  BumpPtrAllocator Alloc;
  StringRef ImportName;
  StringRef Library;
  std::string ImportDescriptorSymbolName;
  std::string NullThunkSymbolName;

public:
  ObjectFactory(StringRef S, MachineTypes M)
      : NativeMachine(M), ImportName(S), Library(llvm::sys::path::stem(S)),
        ImportDescriptorSymbolName((ImportDescriptorPrefix + Library).str()),
        NullThunkSymbolName(
            (NullThunkDataPrefix + Library + NullThunkDataSuffix).str()) {}

  // Creates an Import Descriptor.  This is a small object file which contains a
  // reference to the terminators and contains the library name (entry) for the
  // import name table.  It will force the linker to construct the necessary
  // structure to import symbols from the DLL.
  NewArchiveMember createImportDescriptor(std::vector<uint8_t> &Buffer);

  // Creates a NULL import descriptor.  This is a small object file whcih
  // contains a NULL import descriptor.  It is used to terminate the imports
  // from a specific DLL.
  NewArchiveMember createNullImportDescriptor(std::vector<uint8_t> &Buffer);

  // Create a NULL Thunk Entry.  This is a small object file which contains a
  // NULL Import Address Table entry and a NULL Import Lookup Table Entry.  It
  // is used to terminate the IAT and ILT.
  NewArchiveMember createNullThunk(std::vector<uint8_t> &Buffer);

  // Create a short import file which is described in PE/COFF spec 7. Import
  // Library Format.
  NewArchiveMember createShortImport(StringRef Sym, uint16_t Ordinal,
                                     ImportType Type, ImportNameType NameType,
                                     StringRef ExportName,
                                     MachineTypes Machine);

  // Create a weak external file which is described in PE/COFF Aux Format 3.
  NewArchiveMember createWeakExternal(StringRef Sym, StringRef Weak, bool Imp,
                                      MachineTypes Machine);

  bool is64Bit() const { return COFF::is64Bit(NativeMachine); }
};
} // namespace

NewArchiveMember
ObjectFactory::createImportDescriptor(std::vector<uint8_t> &Buffer) {
  const uint32_t NumberOfSections = 2;
  const uint32_t NumberOfSymbols = 7;
  const uint32_t NumberOfRelocations = 3;

  // COFF Header
  coff_file_header Header{
      u16(NativeMachine),
      u16(NumberOfSections),
      u32(0),
      u32(sizeof(Header) + (NumberOfSections * sizeof(coff_section)) +
          // .idata$2
          sizeof(coff_import_directory_table_entry) +
          NumberOfRelocations * sizeof(coff_relocation) +
          // .idata$4
          (ImportName.size() + 1)),
      u32(NumberOfSymbols),
      u16(0),
      u16(is64Bit() ? C_Invalid : IMAGE_FILE_32BIT_MACHINE),
  };
  append(Buffer, Header);

  // Section Header Table
  const coff_section SectionTable[NumberOfSections] = {
      {{'.', 'i', 'd', 'a', 't', 'a', '$', '2'},
       u32(0),
       u32(0),
       u32(sizeof(coff_import_directory_table_entry)),
       u32(sizeof(coff_file_header) + NumberOfSections * sizeof(coff_section)),
       u32(sizeof(coff_file_header) + NumberOfSections * sizeof(coff_section) +
           sizeof(coff_import_directory_table_entry)),
       u32(0),
       u16(NumberOfRelocations),
       u16(0),
       u32(IMAGE_SCN_ALIGN_4BYTES | IMAGE_SCN_CNT_INITIALIZED_DATA |
           IMAGE_SCN_MEM_READ | IMAGE_SCN_MEM_WRITE)},
      {{'.', 'i', 'd', 'a', 't', 'a', '$', '6'},
       u32(0),
       u32(0),
       u32(ImportName.size() + 1),
       u32(sizeof(coff_file_header) + NumberOfSections * sizeof(coff_section) +
           sizeof(coff_import_directory_table_entry) +
           NumberOfRelocations * sizeof(coff_relocation)),
       u32(0),
       u32(0),
       u16(0),
       u16(0),
       u32(IMAGE_SCN_ALIGN_2BYTES | IMAGE_SCN_CNT_INITIALIZED_DATA |
           IMAGE_SCN_MEM_READ | IMAGE_SCN_MEM_WRITE)},
  };
  append(Buffer, SectionTable);

  // .idata$2
  const coff_import_directory_table_entry ImportDescriptor{
      u32(0), u32(0), u32(0), u32(0), u32(0),
  };
  append(Buffer, ImportDescriptor);

  const coff_relocation RelocationTable[NumberOfRelocations] = {
      {u32(offsetof(coff_import_directory_table_entry, NameRVA)), u32(2),
       u16(getImgRelRelocation(NativeMachine))},
      {u32(offsetof(coff_import_directory_table_entry, ImportLookupTableRVA)),
       u32(3), u16(getImgRelRelocation(NativeMachine))},
      {u32(offsetof(coff_import_directory_table_entry, ImportAddressTableRVA)),
       u32(4), u16(getImgRelRelocation(NativeMachine))},
  };
  append(Buffer, RelocationTable);

  // .idata$6
  auto S = Buffer.size();
  Buffer.resize(S + ImportName.size() + 1);
  memcpy(&Buffer[S], ImportName.data(), ImportName.size());
  Buffer[S + ImportName.size()] = '\0';

  // Symbol Table
  coff_symbol16 SymbolTable[NumberOfSymbols] = {
      {{{0, 0, 0, 0, 0, 0, 0, 0}},
       u32(0),
       u16(1),
       u16(0),
       IMAGE_SYM_CLASS_EXTERNAL,
       0},
      {{{'.', 'i', 'd', 'a', 't', 'a', '$', '2'}},
       u32(0),
       u16(1),
       u16(0),
       IMAGE_SYM_CLASS_SECTION,
       0},
      {{{'.', 'i', 'd', 'a', 't', 'a', '$', '6'}},
       u32(0),
       u16(2),
       u16(0),
       IMAGE_SYM_CLASS_STATIC,
       0},
      {{{'.', 'i', 'd', 'a', 't', 'a', '$', '4'}},
       u32(0),
       u16(0),
       u16(0),
       IMAGE_SYM_CLASS_SECTION,
       0},
      {{{'.', 'i', 'd', 'a', 't', 'a', '$', '5'}},
       u32(0),
       u16(0),
       u16(0),
       IMAGE_SYM_CLASS_SECTION,
       0},
      {{{0, 0, 0, 0, 0, 0, 0, 0}},
       u32(0),
       u16(0),
       u16(0),
       IMAGE_SYM_CLASS_EXTERNAL,
       0},
      {{{0, 0, 0, 0, 0, 0, 0, 0}},
       u32(0),
       u16(0),
       u16(0),
       IMAGE_SYM_CLASS_EXTERNAL,
       0},
  };
  // TODO: Name.Offset.Offset here and in the all similar places below
  // suggests a names refactoring. Maybe StringTableOffset.Value?
  SymbolTable[0].Name.Offset.Offset =
      sizeof(uint32_t);
  SymbolTable[5].Name.Offset.Offset =
      sizeof(uint32_t) + ImportDescriptorSymbolName.length() + 1;
  SymbolTable[6].Name.Offset.Offset =
      sizeof(uint32_t) + ImportDescriptorSymbolName.length() + 1 +
      NullImportDescriptorSymbolName.length() + 1;
  append(Buffer, SymbolTable);

  // String Table
  writeStringTable(Buffer,
                   {ImportDescriptorSymbolName, NullImportDescriptorSymbolName,
                    NullThunkSymbolName});

  StringRef F{reinterpret_cast<const char *>(Buffer.data()), Buffer.size()};
  return {MemoryBufferRef(F, ImportName)};
}

NewArchiveMember
ObjectFactory::createNullImportDescriptor(std::vector<uint8_t> &Buffer) {
  const uint32_t NumberOfSections = 1;
  const uint32_t NumberOfSymbols = 1;

  // COFF Header
  coff_file_header Header{
      u16(NativeMachine),
      u16(NumberOfSections),
      u32(0),
      u32(sizeof(Header) + (NumberOfSections * sizeof(coff_section)) +
          // .idata$3
          sizeof(coff_import_directory_table_entry)),
      u32(NumberOfSymbols),
      u16(0),
      u16(is64Bit() ? C_Invalid : IMAGE_FILE_32BIT_MACHINE),
  };
  append(Buffer, Header);

  // Section Header Table
  const coff_section SectionTable[NumberOfSections] = {
      {{'.', 'i', 'd', 'a', 't', 'a', '$', '3'},
       u32(0),
       u32(0),
       u32(sizeof(coff_import_directory_table_entry)),
       u32(sizeof(coff_file_header) +
           (NumberOfSections * sizeof(coff_section))),
       u32(0),
       u32(0),
       u16(0),
       u16(0),
       u32(IMAGE_SCN_ALIGN_4BYTES | IMAGE_SCN_CNT_INITIALIZED_DATA |
           IMAGE_SCN_MEM_READ | IMAGE_SCN_MEM_WRITE)},
  };
  append(Buffer, SectionTable);

  // .idata$3
  const coff_import_directory_table_entry ImportDescriptor{
      u32(0), u32(0), u32(0), u32(0), u32(0),
  };
  append(Buffer, ImportDescriptor);

  // Symbol Table
  coff_symbol16 SymbolTable[NumberOfSymbols] = {
      {{{0, 0, 0, 0, 0, 0, 0, 0}},
       u32(0),
       u16(1),
       u16(0),
       IMAGE_SYM_CLASS_EXTERNAL,
       0},
  };
  SymbolTable[0].Name.Offset.Offset = sizeof(uint32_t);
  append(Buffer, SymbolTable);

  // String Table
  writeStringTable(Buffer, {NullImportDescriptorSymbolName});

  StringRef F{reinterpret_cast<const char *>(Buffer.data()), Buffer.size()};
  return {MemoryBufferRef(F, ImportName)};
}

NewArchiveMember ObjectFactory::createNullThunk(std::vector<uint8_t> &Buffer) {
  const uint32_t NumberOfSections = 2;
  const uint32_t NumberOfSymbols = 1;
  uint32_t VASize = is64Bit() ? 8 : 4;

  // COFF Header
  coff_file_header Header{
      u16(NativeMachine),
      u16(NumberOfSections),
      u32(0),
      u32(sizeof(Header) + (NumberOfSections * sizeof(coff_section)) +
          // .idata$5
          VASize +
          // .idata$4
          VASize),
      u32(NumberOfSymbols),
      u16(0),
      u16(is64Bit() ? C_Invalid : IMAGE_FILE_32BIT_MACHINE),
  };
  append(Buffer, Header);

  // Section Header Table
  const coff_section SectionTable[NumberOfSections] = {
      {{'.', 'i', 'd', 'a', 't', 'a', '$', '5'},
       u32(0),
       u32(0),
       u32(VASize),
       u32(sizeof(coff_file_header) + NumberOfSections * sizeof(coff_section)),
       u32(0),
       u32(0),
       u16(0),
       u16(0),
       u32((is64Bit() ? IMAGE_SCN_ALIGN_8BYTES : IMAGE_SCN_ALIGN_4BYTES) |
           IMAGE_SCN_CNT_INITIALIZED_DATA | IMAGE_SCN_MEM_READ |
           IMAGE_SCN_MEM_WRITE)},
      {{'.', 'i', 'd', 'a', 't', 'a', '$', '4'},
       u32(0),
       u32(0),
       u32(VASize),
       u32(sizeof(coff_file_header) + NumberOfSections * sizeof(coff_section) +
           VASize),
       u32(0),
       u32(0),
       u16(0),
       u16(0),
       u32((is64Bit() ? IMAGE_SCN_ALIGN_8BYTES : IMAGE_SCN_ALIGN_4BYTES) |
           IMAGE_SCN_CNT_INITIALIZED_DATA | IMAGE_SCN_MEM_READ |
           IMAGE_SCN_MEM_WRITE)},
  };
  append(Buffer, SectionTable);

  // .idata$5, ILT
  append(Buffer, u32(0));
  if (is64Bit())
    append(Buffer, u32(0));

  // .idata$4, IAT
  append(Buffer, u32(0));
  if (is64Bit())
    append(Buffer, u32(0));

  // Symbol Table
  coff_symbol16 SymbolTable[NumberOfSymbols] = {
      {{{0, 0, 0, 0, 0, 0, 0, 0}},
       u32(0),
       u16(1),
       u16(0),
       IMAGE_SYM_CLASS_EXTERNAL,
       0},
  };
  SymbolTable[0].Name.Offset.Offset = sizeof(uint32_t);
  append(Buffer, SymbolTable);

  // String Table
  writeStringTable(Buffer, {NullThunkSymbolName});

  StringRef F{reinterpret_cast<const char *>(Buffer.data()), Buffer.size()};
  return {MemoryBufferRef{F, ImportName}};
}

NewArchiveMember
ObjectFactory::createShortImport(StringRef Sym, uint16_t Ordinal,
                                 ImportType ImportType, ImportNameType NameType,
                                 StringRef ExportName, MachineTypes Machine) {
  size_t ImpSize = ImportName.size() + Sym.size() + 2; // +2 for NULs
  if (!ExportName.empty())
    ImpSize += ExportName.size() + 1;
  size_t Size = sizeof(coff_import_header) + ImpSize;
  char *Buf = Alloc.Allocate<char>(Size);
  memset(Buf, 0, Size);
  char *P = Buf;

  // Write short import library.
  auto *Imp = reinterpret_cast<coff_import_header *>(P);
  P += sizeof(*Imp);
  Imp->Sig2 = 0xFFFF;
  Imp->Machine = Machine;
  Imp->SizeOfData = ImpSize;
  if (Ordinal > 0)
    Imp->OrdinalHint = Ordinal;
  Imp->TypeInfo = (NameType << 2) | ImportType;

  // Write symbol name and DLL name.
  memcpy(P, Sym.data(), Sym.size());
  P += Sym.size() + 1;
  memcpy(P, ImportName.data(), ImportName.size());
  if (!ExportName.empty()) {
    P += ImportName.size() + 1;
    memcpy(P, ExportName.data(), ExportName.size());
  }

  return {MemoryBufferRef(StringRef(Buf, Size), ImportName)};
}

NewArchiveMember ObjectFactory::createWeakExternal(StringRef Sym,
                                                   StringRef Weak, bool Imp,
                                                   MachineTypes Machine) {
  std::vector<uint8_t> Buffer;
  const uint32_t NumberOfSections = 1;
  const uint32_t NumberOfSymbols = 5;

  // COFF Header
  coff_file_header Header{
      u16(Machine),
      u16(NumberOfSections),
      u32(0),
      u32(sizeof(Header) + (NumberOfSections * sizeof(coff_section))),
      u32(NumberOfSymbols),
      u16(0),
      u16(0),
  };
  append(Buffer, Header);

  // Section Header Table
  const coff_section SectionTable[NumberOfSections] = {
      {{'.', 'd', 'r', 'e', 'c', 't', 'v', 'e'},
       u32(0),
       u32(0),
       u32(0),
       u32(0),
       u32(0),
       u32(0),
       u16(0),
       u16(0),
       u32(IMAGE_SCN_LNK_INFO | IMAGE_SCN_LNK_REMOVE)}};
  append(Buffer, SectionTable);

  // Symbol Table
  coff_symbol16 SymbolTable[NumberOfSymbols] = {
      {{{'@', 'c', 'o', 'm', 'p', '.', 'i', 'd'}},
       u32(0),
       u16(0xFFFF),
       u16(0),
       IMAGE_SYM_CLASS_STATIC,
       0},
      {{{'@', 'f', 'e', 'a', 't', '.', '0', '0'}},
       u32(0),
       u16(0xFFFF),
       u16(0),
       IMAGE_SYM_CLASS_STATIC,
       0},
      {{{0, 0, 0, 0, 0, 0, 0, 0}},
       u32(0),
       u16(0),
       u16(0),
       IMAGE_SYM_CLASS_EXTERNAL,
       0},
      {{{0, 0, 0, 0, 0, 0, 0, 0}},
       u32(0),
       u16(0),
       u16(0),
       IMAGE_SYM_CLASS_WEAK_EXTERNAL,
       1},
      {{{2, 0, 0, 0, IMAGE_WEAK_EXTERN_SEARCH_ALIAS, 0, 0, 0}},
       u32(0),
       u16(0),
       u16(0),
       IMAGE_SYM_CLASS_NULL,
       0},
  };
  SymbolTable[2].Name.Offset.Offset = sizeof(uint32_t);

  //__imp_ String Table
  StringRef Prefix = Imp ? "__imp_" : "";
  SymbolTable[3].Name.Offset.Offset =
      sizeof(uint32_t) + Sym.size() + Prefix.size() + 1;
  append(Buffer, SymbolTable);
  writeStringTable(Buffer, {(Prefix + Sym).str(),
                            (Prefix + Weak).str()});

  // Copied here so we can still use writeStringTable
  char *Buf = Alloc.Allocate<char>(Buffer.size());
  memcpy(Buf, Buffer.data(), Buffer.size());
  return {MemoryBufferRef(StringRef(Buf, Buffer.size()), ImportName)};
}

// The import library in the layout link.exe writes (see
// COFFImportLibraryStyle). Measured on link.exe 14.51 output for x86, x64,
// ARM64, ARM64EC and ARM64X; the linker identity is the caller's.
namespace {
struct LinkSection {
  StringRef Name;
  uint32_t Flags;
  std::vector<uint8_t> Data;
  // (offset, symbol index)
  std::vector<std::pair<uint32_t, uint32_t>> Relocs;
};

struct LinkSymbol {
  std::string Name;
  uint32_t Value;
  int16_t Section; // 1-based; 0 undefined; -1 absolute
  uint8_t Class;
};

struct LinkMember {
  std::string Data;
  std::vector<std::string> Symbols;
  std::string SortKey;
  bool EC = false;         // listed in the EC symbol map only
  bool Descriptor = false; // listed in both symbol maps of a hybrid library
};
} // namespace

static void put16(std::vector<uint8_t> &B, uint16_t V) {
  B.push_back(V & 0xFF);
  B.push_back(V >> 8);
}

static void put32(std::vector<uint8_t> &B, uint32_t V) {
  for (int I = 0; I < 4; ++I)
    B.push_back((V >> (8 * I)) & 0xFF);
}

static void putStr(std::vector<uint8_t> &B, StringRef S) {
  B.insert(B.end(), S.begin(), S.end());
}

// The time stamp of a member whose stamp field is still zero: Style.TimeStamp
// or, as link.exe writes, a hash of the content.
static uint32_t memberStamp(ArrayRef<uint8_t> B,
                            const COFFImportLibraryStyle &Style) {
  return Style.TimeStamp ? *Style.TimeStamp : uint32_t(xxh3_64bits(B));
}

// CodeView CPU type of the S_COMPILE2 record.
static uint16_t linkCVMachine(MachineTypes M, bool Hybrid) {
  switch (M) {
  case IMAGE_FILE_MACHINE_I386:
    return 0x03;
  case IMAGE_FILE_MACHINE_ARMNT:
    return 0xF4;
  case IMAGE_FILE_MACHINE_ARM64:
  case IMAGE_FILE_MACHINE_ARM64EC:
  case IMAGE_FILE_MACHINE_ARM64X:
    return Hybrid ? 0xF8 : 0xF6;
  default:
    return 0xD0;
  }
}

// .debug$S: signature 2, S_OBJNAME_ST (signature 0, the DLL name) and
// S_COMPILE2_ST (language 7, the CPU, front-end version 0.0.0, the linker
// version and name), names as length-prefixed strings, no padding.
static std::vector<uint8_t> linkDebugS(StringRef DllName, uint16_t CVMachine,
                                       const COFFImportLibraryStyle &Style) {
  std::vector<uint8_t> B;
  put32(B, 2);
  StringRef Dll = DllName.take_front(255);
  put16(B, uint16_t(2 + 4 + 1 + Dll.size()));
  put16(B, 0x0009); // S_OBJNAME_ST
  put32(B, 0);
  B.push_back(uint8_t(Dll.size()));
  putStr(B, Dll);
  StringRef Id = StringRef(Style.Identity).take_front(255);
  put16(B, uint16_t(2 + 4 + 2 + 6 + 6 + 1 + Id.size()));
  put16(B, 0x1013); // S_COMPILE2_ST
  put32(B, 7);
  put16(B, CVMachine);
  for (int I = 0; I < 3; ++I)
    put16(B, 0);
  for (uint16_t V : Style.Version)
    put16(B, V);
  B.push_back(uint8_t(Id.size()));
  putStr(B, Id);
  return B;
}

// A COFF object as link.exe lays it out: headers, then each section's data
// followed by its relocations, then the symbol and string tables. A section
// without relocations keeps the relocation pointer of the section before it.
static std::string buildLinkObject(MachineTypes Machine, uint16_t RelType,
                                   ArrayRef<LinkSection> Secs,
                                   ArrayRef<LinkSymbol> Syms,
                                   const COFFImportLibraryStyle &Style) {
  std::vector<uint8_t> B;
  size_t Pos = sizeof(coff_file_header) + Secs.size() * sizeof(coff_section);
  std::vector<uint32_t> RawPtr, RelPtr;
  uint32_t LastRel = 0;
  for (const LinkSection &S : Secs) {
    RawPtr.push_back(Pos);
    Pos += S.Data.size();
    if (!S.Relocs.empty()) {
      LastRel = Pos;
      Pos += S.Relocs.size() * sizeof(coff_relocation);
    }
    RelPtr.push_back(LastRel);
  }
  put16(B, Machine);
  put16(B, Secs.size());
  put32(B, 0); // time stamp, set below
  put32(B, Pos);
  put32(B, Syms.size());
  put16(B, 0);
  put16(B, Machine == IMAGE_FILE_MACHINE_I386 ? IMAGE_FILE_32BIT_MACHINE : 0);
  for (size_t I = 0; I < Secs.size(); ++I) {
    std::string N = Secs[I].Name.str();
    N.resize(COFF::NameSize, '\0');
    putStr(B, N);
    put32(B, 0);
    put32(B, 0);
    put32(B, Secs[I].Data.size());
    put32(B, Secs[I].Data.empty() ? 0 : RawPtr[I]);
    put32(B, RelPtr[I]);
    put32(B, 0);
    put16(B, Secs[I].Relocs.size());
    put16(B, 0);
    put32(B, Secs[I].Flags);
  }
  for (const LinkSection &S : Secs) {
    B.insert(B.end(), S.Data.begin(), S.Data.end());
    for (auto [Off, Sym] : S.Relocs) {
      put32(B, Off);
      put32(B, Sym);
      put16(B, RelType);
    }
  }
  std::vector<uint8_t> Str;
  put32(Str, 0);
  for (const LinkSymbol &S : Syms) {
    if (S.Name.size() <= COFF::NameSize) {
      std::string N = S.Name;
      N.resize(COFF::NameSize, '\0');
      putStr(B, N);
    } else {
      put32(B, 0);
      put32(B, Str.size());
      putStr(Str, S.Name);
      Str.push_back(0);
    }
    put32(B, S.Value);
    put16(B, uint16_t(S.Section));
    put16(B, 0);
    B.push_back(S.Class);
    B.push_back(0);
  }
  support::endian::write32le(Str.data(), Str.size());
  B.insert(B.end(), Str.begin(), Str.end());
  support::endian::write32le(&B[4], memberStamp(B, Style));
  return std::string(B.begin(), B.end());
}

static uint32_t sectionSymbolValue(uint32_t Flags) {
  return Flags & ~uint32_t(IMAGE_SCN_ALIGN_MASK);
}

// The three descriptor objects: the import descriptor, the null import
// descriptor and the null thunk.
static void addLinkDescriptors(std::vector<LinkMember> &Out, StringRef DllName,
                               MachineTypes Native, bool Hybrid,
                               const COFFImportLibraryStyle &Style) {
  StringRef Library = sys::path::stem(DllName);
  std::string DescName = (ImportDescriptorPrefix + Library).str();
  std::string ThunkName =
      (NullThunkDataPrefix + Library + NullThunkDataSuffix).str();
  std::string NullName(NullImportDescriptorSymbolName);
  uint16_t RelType = getImgRelRelocation(Native);
  bool Is64 = COFF::is64Bit(Native);
  const uint32_t DebugFlags = IMAGE_SCN_CNT_INITIALIZED_DATA |
                              IMAGE_SCN_ALIGN_1BYTES |
                              IMAGE_SCN_MEM_DISCARDABLE | IMAGE_SCN_MEM_READ;
  const uint32_t Data4 = IMAGE_SCN_ALIGN_4BYTES |
                         IMAGE_SCN_CNT_INITIALIZED_DATA | IMAGE_SCN_MEM_READ |
                         IMAGE_SCN_MEM_WRITE;
  const uint32_t Data2 = IMAGE_SCN_ALIGN_2BYTES |
                         IMAGE_SCN_CNT_INITIALIZED_DATA | IMAGE_SCN_MEM_READ |
                         IMAGE_SCN_MEM_WRITE;
  const uint32_t Thunk =
      (Is64 ? IMAGE_SCN_ALIGN_8BYTES : IMAGE_SCN_ALIGN_4BYTES) |
      IMAGE_SCN_CNT_INITIALIZED_DATA | IMAGE_SCN_MEM_READ | IMAGE_SCN_MEM_WRITE;
  std::vector<uint8_t> Debug =
      linkDebugS(DllName, linkCVMachine(Native, Hybrid), Style);
  LinkSymbol CompId{"@comp.id", Style.CompId, -1, IMAGE_SYM_CLASS_STATIC};

  // The import descriptor; .idata$6 is the DLL name padded to even length.
  {
    std::vector<uint8_t> Name;
    putStr(Name, DllName);
    Name.push_back(0);
    if (Name.size() % 2)
      Name.push_back(0);
    LinkSection Secs[] = {
        {".debug$S", DebugFlags, Debug, {}},
        {".idata$2",
         Data4,
         std::vector<uint8_t>(sizeof(coff_import_directory_table_entry)),
         {{offsetof(coff_import_directory_table_entry, NameRVA), 3},
          {offsetof(coff_import_directory_table_entry, ImportLookupTableRVA),
           4},
          {offsetof(coff_import_directory_table_entry, ImportAddressTableRVA),
           5}}},
        {".idata$6", Data2, Name, {}}};
    uint32_t SecSym = sectionSymbolValue(Data4);
    LinkSymbol Syms[] = {CompId,
                         {DescName, 0, 2, IMAGE_SYM_CLASS_EXTERNAL},
                         {".idata$2", SecSym, 2, IMAGE_SYM_CLASS_SECTION},
                         {".idata$6", 0, 3, IMAGE_SYM_CLASS_STATIC},
                         {".idata$4", SecSym, 0, IMAGE_SYM_CLASS_SECTION},
                         {".idata$5", SecSym, 0, IMAGE_SYM_CLASS_SECTION},
                         {NullName, 0, 0, IMAGE_SYM_CLASS_EXTERNAL},
                         {ThunkName, 0, 0, IMAGE_SYM_CLASS_EXTERNAL}};
    LinkMember M;
    M.Data = buildLinkObject(Native, RelType, Secs, Syms, Style);
    M.Symbols = {DescName};
    M.Descriptor = true;
    Out.push_back(std::move(M));
  }
  // The null import descriptor.
  {
    LinkSection Secs[] = {
        {".debug$S", DebugFlags, Debug, {}},
        {".idata$3",
         Data4,
         std::vector<uint8_t>(sizeof(coff_import_directory_table_entry)),
         {}}};
    LinkSymbol Syms[] = {CompId, {NullName, 0, 2, IMAGE_SYM_CLASS_EXTERNAL}};
    LinkMember M;
    M.Data = buildLinkObject(Native, RelType, Secs, Syms, Style);
    M.Symbols = {NullName};
    M.Descriptor = true;
    Out.push_back(std::move(M));
  }
  // The null thunk: .idata$5 and .idata$4 terminators.
  {
    size_t VASize = Is64 ? 8 : 4;
    LinkSection Secs[] = {
        {".debug$S", DebugFlags, Debug, {}},
        {".idata$5", Thunk, std::vector<uint8_t>(VASize), {}},
        {".idata$4", Thunk, std::vector<uint8_t>(VASize), {}}};
    LinkSymbol Syms[] = {CompId, {ThunkName, 0, 2, IMAGE_SYM_CLASS_EXTERNAL}};
    LinkMember M;
    M.Data = buildLinkObject(Native, RelType, Secs, Syms, Style);
    M.Symbols = {ThunkName};
    M.Descriptor = true;
    Out.push_back(std::move(M));
  }
}

// A short import member: the hint (or the ordinal of an import by ordinal)
// and the time stamp; its symbols as an archive lists them.
static LinkMember linkShortImport(NewArchiveMember Short, uint16_t Hint,
                                  const COFFImportLibraryStyle &Style) {
  StringRef Buf = Short.Buf->getBuffer();
  std::vector<uint8_t> B(Buf.begin(), Buf.end());
  auto *Hdr = reinterpret_cast<coff_import_header *>(B.data());
  if (Hdr->getNameType() != IMPORT_ORDINAL)
    Hdr->OrdinalHint = Hint;
  Hdr->TimeDateStamp = 0;
  Hdr->TimeDateStamp = memberStamp(B, Style);
  LinkMember M;
  M.Data = std::string(B.begin(), B.end());
  M.SortKey = StringRef(M.Data)
                  .substr(sizeof(coff_import_header))
                  .split('\0')
                  .first.str();
  M.EC = COFF::isArm64EC(Hdr->Machine);
  COFFImportFile Imp(MemoryBufferRef(M.Data, ""));
  for (BasicSymbolRef Sym : Imp.symbols()) {
    std::string Name;
    raw_string_ostream OS(Name);
    consumeError(Sym.printName(OS));
    M.Symbols.push_back(Name);
  }
  return M;
}

// The archive: the first linker member lists the symbols of the members in
// the order the exports were met (names within a member sorted), the second
// numbers the members in that order and lists the symbols sorted, an EC
// symbol map follows (after the long names) for ARM64EC and ARM64X, and the
// members are laid out
// descriptors first, then sorted by symbol name. Headers carry date -1 (or
// Style.TimeStamp), empty user and group, mode 0 and the exact size; odd
// members are padded with a newline.
static Error writeLinkArchive(StringRef Path, StringRef DllName,
                              std::vector<LinkMember> &Members,
                              ArrayRef<size_t> SlotOrder, bool Hybrid,
                              const COFFImportLibraryStyle &Style) {
  // Physical order: the descriptors, then the imports sorted by name.
  std::vector<size_t> Phys(Members.size());
  for (size_t I = 0; I < Members.size(); ++I)
    Phys[I] = I;
  std::stable_sort(Phys.begin(), Phys.end(), [&](size_t A, size_t B) {
    if (Members[A].Descriptor || Members[B].Descriptor)
      return Members[A].Descriptor && !Members[B].Descriptor;
    return Members[A].SortKey < Members[B].SortKey;
  });

  auto inRegularMap = [&](const LinkMember &M) { return !M.EC; };
  auto inECMap = [&](const LinkMember &M) {
    return Hybrid && (M.EC || M.Descriptor);
  };

  // Member numbers (1-based) in slot order.
  std::vector<uint32_t> Number(Members.size());
  for (size_t I = 0; I < SlotOrder.size(); ++I)
    Number[SlotOrder[I]] = I + 1;

  std::vector<std::string> FirstNames;
  std::vector<size_t> FirstMember;
  std::vector<std::pair<std::string, uint16_t>> Regular, EC;
  for (size_t Idx : SlotOrder) {
    LinkMember &M = Members[Idx];
    llvm::sort(M.Symbols);
    for (const std::string &S : M.Symbols) {
      if (inRegularMap(M)) {
        FirstNames.push_back(S);
        FirstMember.push_back(Idx);
        Regular.push_back({S, uint16_t(Number[Idx])});
      }
      if (inECMap(M))
        EC.push_back({S, uint16_t(Number[Idx])});
    }
  }
  llvm::stable_sort(Regular,
                    [](auto &A, auto &B) { return A.first < B.first; });
  llvm::stable_sort(EC, [](auto &A, auto &B) { return A.first < B.first; });

  auto namesSize = [](auto &Range) {
    size_t N = 0;
    for (auto &E : Range)
      N += E.size() + 1;
    return N;
  };
  size_t RegularNames = namesSize(FirstNames);
  size_t ECNames = 0;
  for (auto &E : EC)
    ECNames += E.first.size() + 1;
  size_t Size0 = 4 + 4 * FirstNames.size() + RegularNames;
  size_t Size1 =
      4 + 4 * SlotOrder.size() + 4 + 2 * Regular.size() + RegularNames;
  size_t SizeEC = 4 + 2 * EC.size() + ECNames;
  bool LongName = DllName.size() + 1 > 16;
  size_t SizeLong = DllName.size() + 1;

  auto padded = [](size_t N) { return N + (N & 1); };
  // The on-disk member header (60 bytes), not the reader's ArchiveMemberHeader
  // class, whose size is that of its pointers.
  const size_t HdrSize = sizeof(UnixArMemHdrType);
  static_assert(sizeof(UnixArMemHdrType) == 60, "ar member header");
  size_t Pos = 8 + HdrSize + padded(Size0) + HdrSize + padded(Size1);
  if (Hybrid)
    Pos += HdrSize + padded(SizeEC);
  if (LongName)
    Pos += HdrSize + padded(SizeLong);
  std::vector<uint32_t> Offset(Members.size());
  for (size_t Idx : Phys) {
    Offset[Idx] = Pos;
    Pos += HdrSize + padded(Members[Idx].Data.size());
  }

  const std::string Date =
      Style.TimeStamp ? std::to_string(*Style.TimeStamp) : "-1";
  std::string Out = "!<arch>\n";
  auto header = [&](StringRef Name, size_t Size) {
    std::string H;
    raw_string_ostream OS(H);
    OS << left_justify(Name, 16) << left_justify(Date, 12)
       << left_justify("", 6) << left_justify("", 6) << left_justify("0", 8)
       << left_justify(std::to_string(Size), 10) << "`\n";
    Out += H;
  };
  auto pad = [&](size_t Size) {
    if (Size & 1)
      Out += '\n';
  };
  auto be32 = [&](uint32_t V) {
    char B[4];
    support::endian::write32be(B, V);
    Out.append(B, 4);
  };
  auto le32 = [&](uint32_t V) {
    char B[4];
    support::endian::write32le(B, V);
    Out.append(B, 4);
  };
  auto le16 = [&](uint16_t V) {
    char B[2];
    support::endian::write16le(B, V);
    Out.append(B, 2);
  };

  header("/", Size0);
  be32(FirstNames.size());
  for (size_t Idx : FirstMember)
    be32(Offset[Idx]);
  for (const std::string &S : FirstNames)
    Out.append(S.c_str(), S.size() + 1);
  pad(Size0);

  header("/", Size1);
  le32(SlotOrder.size());
  for (size_t Idx : SlotOrder)
    le32(Offset[Idx]);
  le32(Regular.size());
  for (auto &E : Regular)
    le16(E.second);
  for (auto &E : Regular)
    Out.append(E.first.c_str(), E.first.size() + 1);
  pad(Size1);

  // The long names, then the EC symbol map (where LLVM's reader expects it;
  // link.exe's order of the two was not measured).
  std::string MemberName = (DllName + "/").str();
  if (LongName) {
    header("//", SizeLong);
    Out.append(DllName.data(), DllName.size());
    Out += '\0';
    pad(SizeLong);
    MemberName = "/0";
  }

  if (Hybrid) {
    header("/<ECSYMBOLS>/", SizeEC);
    le32(EC.size());
    for (auto &E : EC)
      le16(E.second);
    for (auto &E : EC)
      Out.append(E.first.c_str(), E.first.size() + 1);
    pad(SizeEC);
  }
  for (size_t Idx : Phys) {
    header(MemberName, Members[Idx].Data.size());
    Out += Members[Idx].Data;
    pad(Members[Idx].Data.size());
  }

  return writeToOutput(Path, [&](raw_ostream &OS) {
    OS << Out;
    return Error::success();
  });
}

COFFImportLibraryStyle getOpenRTImportLibraryStyle() {
  COFFImportLibraryStyle S;
  S.Identity = OpenRTLinkIdentity;
  S.Version[0] = OpenRTLinkVersion[0];
  S.Version[1] = OpenRTLinkVersion[1];
  S.Version[2] = OpenRTLinkVersion[2];
  S.CompId = (0x0101u << 16) | OpenRTLinkVersion[2];
  return S;
}

void applyLinkImportRules(MutableArrayRef<COFFShortExport> Exports,
                          ArrayRef<std::string> Keys, bool ZeroHints) {
  assert(Exports.size() == Keys.size());
  std::vector<size_t> Named;
  for (size_t I = 0; I != Exports.size(); ++I)
    if (!Keys[I].empty())
      Named.push_back(I);
  llvm::stable_sort(Named,
                    [&](size_t A, size_t B) { return Keys[A] < Keys[B]; });
  for (size_t N = 0; N != Named.size(); ++N)
    Exports[Named[N]].Hint = ZeroHints ? 0 : N;
  for (COFFShortExport &E : Exports)
    if (E.Ordinal)
      E.Noname = true;
}

Error writeImportLibrary(StringRef ImportName, StringRef Path,
                         ArrayRef<COFFShortExport> Exports,
                         MachineTypes Machine, bool MinGW,
                         ArrayRef<COFFShortExport> NativeExports,
                         const COFFImportLibraryStyle *Style) {

  MachineTypes NativeMachine = Machine;
  bool Hybrid = isArm64EC(Machine);
  if (isArm64EC(Machine)) {
    NativeMachine = IMAGE_FILE_MACHINE_ARM64;
    Machine = IMAGE_FILE_MACHINE_ARM64EC;
  }

  std::vector<NewArchiveMember> Members;
  ObjectFactory OF(llvm::sys::path::filename(ImportName), NativeMachine);

  // With a style, the members are collected as LinkMembers; MainIdx and
  // NativeIdx keep the order the exports came in.
  std::vector<LinkMember> LinkMembers;
  std::vector<size_t> MainIdx, NativeIdx;
  // The descriptor members point into these buffers, so they live until
  // writeArchive below has written the library.
  std::vector<uint8_t> ImportDescriptor, NullImportDescriptor, NullThunk;
  if (Style) {
    addLinkDescriptors(LinkMembers, llvm::sys::path::filename(ImportName),
                       NativeMachine, Hybrid, *Style);
  } else {
    Members.push_back(OF.createImportDescriptor(ImportDescriptor));
    Members.push_back(OF.createNullImportDescriptor(NullImportDescriptor));
    Members.push_back(OF.createNullThunk(NullThunk));
  }
  auto addShort = [&](NewArchiveMember M, uint16_t Hint, bool Native) {
    if (!Style) {
      Members.push_back(std::move(M));
      return;
    }
    (Native ? NativeIdx : MainIdx).push_back(LinkMembers.size());
    LinkMembers.push_back(linkShortImport(std::move(M), Hint, *Style));
  };
  auto addWeak = [&](NewArchiveMember M, StringRef Weak, bool Imp,
                     bool Native) {
    if (!Style) {
      Members.push_back(std::move(M));
      return;
    }
    LinkMember L;
    L.Data = M.Buf->getBuffer().str();
    if (Style->TimeStamp)
      support::endian::write32le(&L.Data[4], *Style->TimeStamp);
    L.Symbols = {((Imp ? "__imp_" : "") + Weak).str()};
    L.SortKey = Weak.str();
    L.EC = isArm64EC(Native ? NativeMachine : Machine);
    (Native ? NativeIdx : MainIdx).push_back(LinkMembers.size());
    LinkMembers.push_back(std::move(L));
  };

  auto addExports = [&](ArrayRef<COFFShortExport> Exp, MachineTypes M,
                        bool Native) -> Error {
    StringMap<std::string> RegularImports;
    struct Deferred {
      std::string Name;
      ImportType ImpType;
      const COFFShortExport *Export;
    };
    SmallVector<Deferred, 0> Renames;
    for (const COFFShortExport &E : Exp) {
      if (E.Private)
        continue;

      ImportType ImportType = IMPORT_CODE;
      if (E.Data)
        ImportType = IMPORT_DATA;
      if (E.Constant)
        ImportType = IMPORT_CONST;

      StringRef SymbolName = E.SymbolName.empty() ? E.Name : E.SymbolName;
      std::string Name;

      if (E.ExtName.empty()) {
        Name = std::string(SymbolName);
      } else {
        Expected<std::string> ReplacedName =
            object::replace(SymbolName, E.Name, E.ExtName);
        if (!ReplacedName)
          return ReplacedName.takeError();
        Name.swap(*ReplacedName);
      }

      ImportNameType NameType;
      std::string ExportName;
      if (E.Noname) {
        NameType = IMPORT_ORDINAL;
        // link.exe 14.51 (probed): an ordinal import keeps its EXPORTAS
        // name after the DLL name.
        if (Style)
          ExportName = E.ExportAs;
        // lib.exe 14.51 (measured): an x86 import by ordinal "n @7 NONAME" imports "_n".
        if (Style && Machine == IMAGE_FILE_MACHINE_I386 && Name[0] != '_' &&
            Name[0] != '?' && Name[0] != '@' &&
            Name.find('@') == std::string::npos)
          Name = "_" + Name;
      } else if (!E.ExportAs.empty()) {
        NameType = IMPORT_NAME_EXPORTAS;
        ExportName = E.ExportAs;
      } else if (!E.ImportName.empty()) {
        // If we need to import from a specific ImportName, we may need to use
        // a weak alias (which needs another import to point at). But if we can
        // express ImportName based on the symbol name and a specific NameType,
        // prefer that over an alias.
        if (Machine == IMAGE_FILE_MACHINE_I386 &&
            applyNameType(IMPORT_NAME_UNDECORATE, Name) == E.ImportName)
          NameType = IMPORT_NAME_UNDECORATE;
        else if (Machine == IMAGE_FILE_MACHINE_I386 &&
                 applyNameType(IMPORT_NAME_NOPREFIX, Name) == E.ImportName)
          NameType = IMPORT_NAME_NOPREFIX;
        else if (isArm64EC(M)) {
          NameType = IMPORT_NAME_EXPORTAS;
          ExportName = E.ImportName;
        } else if (Name == E.ImportName)
          NameType = IMPORT_NAME;
        else {
          Deferred D;
          D.Name = Name;
          D.ImpType = ImportType;
          D.Export = &E;
          Renames.push_back(D);
          continue;
        }
      } else {
        NameType = E.NameType ? *E.NameType
                              : getNameType(SymbolName, E.Name, M, MinGW);
      }

      // On ARM64EC, use EXPORTAS to import demangled name for mangled symbols.
      if (ImportType == IMPORT_CODE && isArm64EC(M)) {
        if (std::optional<std::string> MangledName =
                getArm64ECMangledFunctionName(Name)) {
          if (!E.Noname && ExportName.empty()) {
            NameType = IMPORT_NAME_EXPORTAS;
            ExportName.swap(Name);
          } else if (Style && ExportName.empty()) {
            // lib.exe 14.51 (probed, F224): an ARM64EC import by ordinal
            // keeps the demangled name after the DLL name.
            ExportName = Name;
          }
          Name = std::move(*MangledName);
        } else if (!E.Noname && ExportName.empty()) {
          std::optional<std::string> DemangledName =
              getArm64ECDemangledFunctionName(Name);
          if (!DemangledName)
            return make_error<StringError>(
                StringRef(Twine("Invalid ARM64EC function name '" + Name + "'")
                              .str()),
                object_error::parse_failed);
          NameType = IMPORT_NAME_EXPORTAS;
          ExportName = std::move(*DemangledName);
        }
      }

      RegularImports[applyNameType(NameType, Name)] = Name;
      addShort(OF.createShortImport(Name, E.Ordinal, ImportType, NameType,
                                    ExportName, M),
               E.Hint, Native);
    }
    for (const auto &D : Renames) {
      auto It = RegularImports.find(D.Export->ImportName);
      if (It != RegularImports.end()) {
        // We have a regular import entry for a symbol with the name we
        // want to reference; produce an alias pointing at that.
        StringRef Symbol = It->second;
        if (D.ImpType == IMPORT_CODE)
          addWeak(OF.createWeakExternal(Symbol, D.Name, false, M), D.Name,
                  false, Native);
        addWeak(OF.createWeakExternal(Symbol, D.Name, true, M), D.Name, true,
                Native);
      } else {
        addShort(OF.createShortImport(D.Name, D.Export->Ordinal, D.ImpType,
                                      IMPORT_NAME_EXPORTAS,
                                      D.Export->ImportName, M),
                 D.Export->Hint, Native);
      }
    }
    return Error::success();
  };

  if (Error e = addExports(Exports, Machine, false))
    return e;
  if (Error e = addExports(NativeExports, NativeMachine, true))
    return e;

  if (Style) {
    // link.exe numbers the native imports of an ARM64X library before the
    // EC ones.
    std::vector<size_t> SlotOrder = {0, 1, 2};
    llvm::append_range(SlotOrder, NativeIdx);
    llvm::append_range(SlotOrder, MainIdx);
    return writeLinkArchive(Path, llvm::sys::path::filename(ImportName),
                            LinkMembers, SlotOrder, Hybrid, *Style);
  }

  return writeArchive(Path, Members, SymtabWritingMode::NormalSymtab,
                      object::Archive::K_COFF,
                      /*Deterministic*/ true, /*Thin*/ false,
                      /*OldArchiveBuf*/ nullptr, isArm64EC(Machine));
}

} // namespace object
} // namespace llvm
