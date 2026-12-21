//===- ExpFile.cpp --------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The export file (.exp) written beside the import library, in the layout
// link.exe 14.51 writes (measured on its output for x64 and x86; the linker
// identity and the paths are lld-link's own):
//
// A COFF object with two sections and TimeDateStamp FFFFFFFF.
//
// .edata (IMAGE_SCN_CNT_INITIALIZED_DATA | MEM_READ): the export directory
// (TimeDateStamp FFFFFFFF, Base, NumberOfFunctions, NumberOfNames), then
// rgpv (4 bytes per ordinal from Base), rgszName (4 bytes per named export),
// rgwOrd (2 bytes per named export, ordinal - Base), then szName (the image
// name) followed by the export names in name order, a forwarder's target
// string right after its name. Everything that is an address is left zero and
// relocated (ADDR32NB): the directory's Name, AddressOfFunctions,
// AddressOfNames and AddressOfNameOrdinals to the statics szName, rgpv,
// rgszName and rgwOrd; per export in name order, its rgpv slot to the
// exported symbol (undefined external; a forwarder: a static on its target
// string, named after the export), then its rgszName slot to the static
// $Nddddd (its ordinal) on its name.
//
// .debug$S (ALIGN_1BYTES, DISCARDABLE): CodeView signature 4, one symbols
// subsection with S_OBJNAME (the .exp path as given), S_COMPILE3 (link
// version), S_ENVBLOCK (cwd, exe) and one S_EXPORT per export in name order
// (ordinal; flags DATA 2, PRIVATE 4, NONAME 8, explicit ordinal 0x10,
// forwarder 0x20; the internal symbol name). With /DEF a file checksum
// (SHA-256 of the .def) and a string table with the .def's full path follow.
//
// Symbols: @comp.id, @feat.00, the two section symbols (no aux records),
// szName, rgpv, rgszName, rgwOrd, the $N statics, then one symbol per export
// in name order (two exports of one symbol give two undefined symbols).
//
//===----------------------------------------------------------------------===//

#include "COFFLinkerContext.h"
#include "Config.h"
#include "Driver.h"
#include "SymbolTable.h"
#include "Symbols.h"
#include "lld/Common/ErrorHandler.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/BinaryFormat/COFF.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/Format.h"
#include "llvm/Support/MathExtras.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/SHA256.h"
#include "llvm/Support/raw_ostream.h"
#include <array>

using namespace llvm;
using namespace llvm::COFF;
using namespace llvm::support;

namespace lld::coff {

namespace {
// A little-endian byte buffer.
struct Bytes {
  std::string data;
  size_t size() const { return data.size(); }
  void u8(uint8_t v) { data.push_back(char(v)); }
  void u16(uint16_t v) {
    char b[2];
    endian::write16le(b, v);
    data.append(b, 2);
  }
  void u32(uint32_t v) {
    char b[4];
    endian::write32le(b, v);
    data.append(b, 4);
  }
  void str(StringRef s) {
    data.append(s.data(), s.size());
    data.push_back('\0');
  }
  void raw(StringRef s) { data.append(s.data(), s.size()); }
  void zeros(size_t n) { data.append(n, '\0'); }
  void alignTo(size_t a) {
    while (data.size() % a)
      data.push_back('\0');
  }
  void put16(size_t off, uint16_t v) { endian::write16le(&data[off], v); }
  void put32(size_t off, uint32_t v) { endian::write32le(&data[off], v); }
};

struct Sym {
  std::string name;
  uint32_t value;
  int16_t section; // 1-based; 0 undefined; -1 absolute
  uint8_t storageClass;
};

struct Reloc {
  uint32_t offset;
  uint32_t symbol;
};
} // namespace

static uint16_t relocType(MachineTypes m) {
  switch (m) {
  case I386:
    return IMAGE_REL_I386_DIR32NB;
  case ARMNT:
    return IMAGE_REL_ARM_ADDR32NB;
  case ARM64:
    return IMAGE_REL_ARM64_ADDR32NB;
  default:
    return IMAGE_REL_AMD64_ADDR32NB;
  }
}

// CodeView CPU type of S_COMPILE3.
static uint16_t cvMachine(MachineTypes m) {
  switch (m) {
  case I386:
    return 0x03; // Intel80386
  case ARMNT:
    return 0xF4; // ARMNT
  case ARM64:
    return 0xF6; // ARM64
  default:
    return 0xD0; // X64
  }
}

// Appends a CodeView symbol record: length, kind, body.
static void cvRecord(Bytes &out, uint16_t kind, const Bytes &body) {
  out.u16(uint16_t(2 + body.size()));
  out.u16(kind);
  out.raw(body.data);
}

void writeExportFile(COFFLinkerContext &ctx, SymbolTable &symtab,
                     StringRef path, StringRef dllName) {
  Configuration &config = ctx.config;
  MachineTypes machine = config.machine;
  std::vector<const Export *> exps;
  for (const Export &e : symtab.exports)
    exps.push_back(&e);

  uint32_t base = 0, maxOrd = 0, numNames = 0;
  for (const Export *e : exps) {
    base = base ? std::min<uint32_t>(base, e->ordinal) : e->ordinal;
    maxOrd = std::max<uint32_t>(maxOrd, e->ordinal);
    if (!e->noname)
      ++numNames;
  }
  if (!base)
    base = 1;
  uint32_t numFuncs = exps.empty() ? 0 : maxOrd - base + 1;

  // .edata
  const uint32_t rgpv = 40;
  const uint32_t rgszName = rgpv + 4 * numFuncs;
  const uint32_t rgwOrd = rgszName + 4 * numNames;
  const uint32_t szName = rgwOrd + 2 * numNames;
  Bytes edata;
  edata.zeros(szName);
  edata.put32(4, 0xFFFFFFFF);
  edata.put32(0x10, base);
  edata.put32(0x14, numFuncs);
  edata.put32(0x18, numNames);
  edata.str(dllName);
  std::vector<uint32_t> nameOff(exps.size()), fwdOff(exps.size());
  for (size_t i = 0; i < exps.size(); ++i) {
    if (!exps[i]->noname) {
      nameOff[i] = edata.size();
      edata.str(exps[i]->exportName);
    }
    if (!exps[i]->forwardTo.empty()) {
      fwdOff[i] = edata.size();
      edata.str(exps[i]->forwardTo);
    }
  }
  for (size_t i = 0, n = 0; i < exps.size(); ++i)
    if (!exps[i]->noname)
      edata.put16(rgwOrd + 2 * n++, exps[i]->ordinal - base);

  auto internalName = [](const Export *e) {
    return e->symbolName.empty() ? e->name : e->symbolName;
  };

  // Symbols.
  std::vector<Sym> syms;
  syms.push_back({"@comp.id", (0x0100u << 16) | linkVersion[2], -1,
                  IMAGE_SYM_CLASS_STATIC});
  syms.push_back({"@feat.00", 0x810, -1, IMAGE_SYM_CLASS_STATIC});
  syms.push_back({".edata", 0, 1, IMAGE_SYM_CLASS_STATIC});
  syms.push_back({".debug$S", 0, 2, IMAGE_SYM_CLASS_STATIC});
  syms.push_back({"szName", szName, 1, IMAGE_SYM_CLASS_STATIC});
  syms.push_back({"rgpv", rgpv, 1, IMAGE_SYM_CLASS_STATIC});
  syms.push_back({"rgszName", rgszName, 1, IMAGE_SYM_CLASS_STATIC});
  syms.push_back({"rgwOrd", rgwOrd, 1, IMAGE_SYM_CLASS_STATIC});
  std::vector<uint32_t> nameSym(exps.size()), targetSym(exps.size());
  for (size_t i = 0; i < exps.size(); ++i) {
    if (exps[i]->noname)
      continue;
    nameSym[i] = syms.size();
    std::string n;
    raw_string_ostream(n) << "$N" << format("%05u", exps[i]->ordinal);
    syms.push_back({n, nameOff[i], 1, IMAGE_SYM_CLASS_STATIC});
  }
  for (size_t i = 0; i < exps.size(); ++i) {
    targetSym[i] = syms.size();
    if (!exps[i]->forwardTo.empty())
      syms.push_back(
          {exps[i]->name.str(), fwdOff[i], 1, IMAGE_SYM_CLASS_STATIC});
    else
      syms.push_back(
          {internalName(exps[i]).str(), 0, 0, IMAGE_SYM_CLASS_EXTERNAL});
  }

  // Relocations.
  std::vector<Reloc> relocs = {{0x0C, 4}, {0x1C, 5}, {0x20, 6}, {0x24, 7}};
  for (size_t i = 0, n = 0; i < exps.size(); ++i) {
    relocs.push_back({rgpv + 4 * (exps[i]->ordinal - base), targetSym[i]});
    if (!exps[i]->noname)
      relocs.push_back({uint32_t(rgszName + 4 * n++), nameSym[i]});
  }

  // .debug$S
  Bytes debug;
  debug.u32(4);    // CV_SIGNATURE_C13
  debug.u32(0xF1); // DEBUG_S_SYMBOLS
  size_t lenOff = debug.size();
  debug.u32(0);
  size_t start = debug.size();
  {
    Bytes b;
    b.u32(0); // signature
    b.str(path);
    cvRecord(debug, 0x1101, b); // S_OBJNAME
  }
  {
    Bytes b;
    b.u32(0x00080007); // language 7 (link), flags as link.exe
    b.u16(cvMachine(machine));
    for (int i = 0; i < 4; ++i)
      b.u16(0); // front-end version
    for (uint16_t v : linkVersion)
      b.u16(v); // back-end version
    b.str(linkIdentity);
    cvRecord(debug, 0x113C, b); // S_COMPILE3
  }
  {
    SmallString<128> cwd;
    if (sys::fs::current_path(cwd))
      cwd.clear();
    std::string argv0 = config.argv.empty() ? "lld-link" : config.argv[0].str();
    std::string exe = sys::fs::getMainExecutable(argv0.c_str(), nullptr);
    Bytes b;
    b.u8(0);
    b.str("cwd");
    b.str(cwd);
    b.str("exe");
    b.str(exe);
    b.u8(0);
    cvRecord(debug, 0x113D, b); // S_ENVBLOCK
  }
  for (const Export *e : exps) {
    uint16_t flags = 0;
    if (e->data)
      flags |= 0x2;
    if (e->isPrivate)
      flags |= 0x4;
    if (e->noname)
      flags |= 0x8;
    if (e->explicitOrdinal)
      flags |= 0x10;
    if (!e->forwardTo.empty())
      flags |= 0x20;
    Bytes b;
    b.u16(e->ordinal);
    b.u16(flags);
    b.str(internalName(e));
    cvRecord(debug, 0x1138, b); // S_EXPORT
  }
  debug.put32(lenOff, debug.size() - start);
  if (!config.defFile.empty()) {
    ErrorOr<std::unique_ptr<MemoryBuffer>> def = MemoryBuffer::getFile(
        config.defFile, /*IsText=*/false, /*RequiresNullTerminator=*/false);
    if (def) {
      SmallString<128> defPath(config.defFile);
      sys::fs::make_absolute(defPath);
      sys::path::native(defPath);
      std::array<uint8_t, 32> hash =
          SHA256::hash(arrayRefFromStringRef((*def)->getBuffer()));
      debug.alignTo(4);
      debug.u32(0xF4); // DEBUG_S_FILECHKSMS
      debug.u32(0x28);
      debug.u32(1); // the name's offset in the string table
      debug.u8(32); // checksum size
      debug.u8(3);  // CHKSUM_TYPE_SHA_256
      debug.raw(toStringRef(ArrayRef<uint8_t>(hash)));
      debug.u16(0);
      debug.u32(0xF3); // DEBUG_S_STRINGTABLE
      debug.u32(uint32_t(defPath.size() + 2));
      debug.u8(0);
      debug.str(defPath);
    }
  }

  // The object file.
  const uint32_t headers = COFF::Header16Size + 2 * COFF::SectionSize;
  const uint32_t edataPtr = headers;
  const uint32_t relocPtr = alignTo(edataPtr + edata.size(), 2);
  const uint32_t debugPtr = relocPtr + relocs.size() * COFF::RelocationSize;
  const uint32_t symPtr = debugPtr + debug.size();

  Bytes out;
  out.u16(machine);
  out.u16(2);
  out.u32(0xFFFFFFFF);
  out.u32(symPtr);
  out.u32(syms.size());
  out.u16(0);
  out.u16(machine == I386 ? IMAGE_FILE_32BIT_MACHINE : 0);

  auto section = [&](StringRef name, uint32_t size, uint32_t ptr,
                     uint32_t relPtr, uint16_t numRel, uint32_t flags) {
    std::string n = name.str();
    n.resize(8, '\0');
    out.raw(n);
    out.u32(0);
    out.u32(0);
    out.u32(size);
    out.u32(ptr);
    out.u32(relPtr);
    out.u32(0);
    out.u16(numRel);
    out.u16(0);
    out.u32(flags);
  };
  section(".edata", edata.size(), edataPtr, relocPtr, relocs.size(),
          IMAGE_SCN_CNT_INITIALIZED_DATA | IMAGE_SCN_MEM_READ);
  section(".debug$S", debug.size(), debugPtr, 0, 0,
          IMAGE_SCN_CNT_INITIALIZED_DATA | IMAGE_SCN_ALIGN_1BYTES |
              IMAGE_SCN_MEM_DISCARDABLE | IMAGE_SCN_MEM_READ);
  out.raw(edata.data);
  out.alignTo(2);
  uint16_t type = relocType(machine);
  for (const Reloc &r : relocs) {
    out.u32(r.offset);
    out.u32(r.symbol);
    out.u16(type);
  }
  out.raw(debug.data);

  Bytes strtab;
  strtab.u32(0);
  for (const Sym &s : syms) {
    if (s.name.size() <= COFF::NameSize) {
      std::string n = s.name;
      n.resize(COFF::NameSize, '\0');
      out.raw(n);
    } else {
      out.u32(0);
      out.u32(strtab.size());
      strtab.str(s.name);
    }
    out.u32(s.value);
    out.u16(uint16_t(s.section));
    out.u16(0);
    out.u8(s.storageClass);
    out.u8(0);
  }
  strtab.put32(0, strtab.size());
  out.raw(strtab.data);

  std::error_code ec;
  raw_fd_ostream os(path, ec, sys::fs::OF_None);
  if (ec) {
    Err(ctx) << "cannot open " << path << ": " << ec.message();
    return;
  }
  os << out.data;
}

} // namespace lld::coff
