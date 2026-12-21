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
// szName, rgpv, rgszName, rgwOrd (both only with a named export), the $N
// statics, then one symbol per export in name order (two exports of one
// symbol give two undefined symbols).
//
// ARM64EC and ARM64X (measured likewise): see writeExpObject and
// writeExportFile below.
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
#include "llvm/IR/Mangler.h"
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
  uint16_t type = 0;
  bool longFrom8 = false; // an 8-character name goes to the string table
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
  case ARM64EC:
  case ARM64X:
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

// The key an export is laid out by: on ARM64EC the internal (mangled) name
// of a code export, "#name"; otherwise the exported name.
static std::string ecKey(const Export *e, bool ec) {
  if (ec && !e->data && !e->constant && e->forwardTo.empty())
    if (std::optional<std::string> m =
            getArm64ECMangledFunctionName(e->exportName))
      return *m;
  return e->exportName.str();
}

static uint32_t numFunctions(ArrayRef<Export> exports) {
  uint32_t base = 0, maxOrd = 0;
  for (const Export &e : exports) {
    base = base ? std::min<uint32_t>(base, e.ordinal) : e.ordinal;
    maxOrd = std::max<uint32_t>(maxOrd, e.ordinal);
  }
  return exports.empty() ? 0 : maxOrd - (base ? base : 1) + 1;
}

// One .exp object. On ARM64EC (ec) the exports are laid out in the order of
// their internal names (ordinals, name strings, relocations, S_EXPORT
// records), while rgszName, rgwOrd and the $N statics stay in name order; a
// code export's rgpv slot points to its x64 entry thunk "EXP+#name" in
// .hexpthk, listed in .gfids$y and described by an S_THUNK32 record in a
// second .debug$S. rgpvSlots: on ARM64EC and ARM64X rgpv reserves the
// functions of both views.
static void writeExpObject(COFFLinkerContext &ctx, ArrayRef<Export> exports,
                           StringRef path, StringRef dllName,
                           MachineTypes fileMachine, uint16_t cvCpu, bool ec,
                           uint32_t rgpvSlots) {
  Configuration &config = ctx.config;
  std::vector<const Export *> exps; // name order
  for (const Export &e : exports)
    exps.push_back(&e);
  std::vector<std::string> key(exps.size());
  for (size_t i = 0; i < exps.size(); ++i)
    key[i] = ecKey(exps[i], ec);
  std::vector<size_t> keyOrder(exps.size());
  for (size_t i = 0; i < exps.size(); ++i)
    keyOrder[i] = i;
  llvm::stable_sort(keyOrder,
                    [&](size_t a, size_t b) { return key[a] < key[b]; });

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
  rgpvSlots = std::max(rgpvSlots, numFuncs);

  // .edata
  const uint32_t rgpv = 40;
  const uint32_t rgszName = rgpv + 4 * rgpvSlots;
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
  for (size_t i : keyOrder) {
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

  auto internalName = [&](const Export *e) -> std::string {
    StringRef n = e->symbolName.empty() ? e->name : e->symbolName;
    if (ec && !e->data && !e->constant)
      if (std::optional<std::string> m = getArm64ECMangledFunctionName(n))
        return *m;
    return n.str();
  };
  auto isThunked = [&](const Export *e) {
    return ec && !e->data && !e->constant && e->forwardTo.empty();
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
  if (numNames) {
    syms.push_back({"rgszName", rgszName, 1, IMAGE_SYM_CLASS_STATIC});
    syms.push_back({"rgwOrd", rgwOrd, 1, IMAGE_SYM_CLASS_STATIC});
  }
  std::vector<uint32_t> nameSym, targetSym(exps.size()),
      thunkSym(exps.size());
  for (size_t i = 0; i < exps.size(); ++i) {
    if (exps[i]->noname)
      continue;
    nameSym.push_back(syms.size());
    std::string n;
    raw_string_ostream(n) << "$N" << format("%05u", exps[i]->ordinal);
    syms.push_back({n, nameOff[i], 1, IMAGE_SYM_CLASS_STATIC});
  }
  for (size_t i : keyOrder) {
    targetSym[i] = syms.size();
    if (!exps[i]->forwardTo.empty())
      syms.push_back(
          {exps[i]->name.str(), fwdOff[i], 1, IMAGE_SYM_CLASS_STATIC});
    else
      syms.push_back({internalName(exps[i]), 0, 0, IMAGE_SYM_CLASS_EXTERNAL});
  }
  std::vector<size_t> thunked;
  for (size_t i : keyOrder)
    if (isThunked(exps[i])) {
      thunkSym[i] = syms.size();
      Sym s{"EXP+" + key[i], uint32_t(0x10 * thunked.size()), 3,
            IMAGE_SYM_CLASS_EXTERNAL};
      s.type = IMAGE_SYM_DTYPE_FUNCTION << SCT_COMPLEX_TYPE_SHIFT;
      s.longFrom8 = true;
      syms.push_back(s);
      thunked.push_back(i);
    }

  // Relocations.
  std::vector<Reloc> relocs = {{0x0C, 4}, {0x1C, 5}};
  if (numNames) {
    relocs.push_back({0x20, 6});
    relocs.push_back({0x24, 7});
  }
  for (size_t k = 0, n = 0; k < keyOrder.size(); ++k) {
    size_t i = keyOrder[k];
    relocs.push_back({rgpv + 4 * (exps[i]->ordinal - base),
                      isThunked(exps[i]) ? thunkSym[i] : targetSym[i]});
    if (!exps[i]->noname) {
      relocs.push_back({uint32_t(rgszName + 4 * n), nameSym[n]});
      ++n;
    }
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
    b.u16(cvCpu);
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
  for (size_t i : keyOrder) {
    const Export *e = exps[i];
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

  // ARM64EC: the entry thunks (an x64 prologue jumping to the export),
  // .gfids$y and their S_THUNK32 records.
  Bytes thunks, gfids, thunkDebug;
  std::vector<std::pair<uint32_t, uint32_t>> thunkRel; // offset, symbol
  std::vector<std::tuple<uint32_t, uint32_t, uint16_t>> thunkDebugRel;
  if (!thunked.empty()) {
    static const uint8_t code[] = {0x48, 0x8b, 0xc4, 0x48, 0x89, 0x58,
                                   0x20, 0x55, 0x5d, 0xe9};
    for (size_t i : thunked) {
      thunks.raw(StringRef(reinterpret_cast<const char *>(code), sizeof(code)));
      thunkRel.push_back({uint32_t(thunks.size()), targetSym[i]});
      thunks.u32(0);
      thunks.u8(0xcc);
      thunks.u8(0xcc);
      gfids.u32(thunkSym[i]);
    }
    thunkDebug.u32(4);
    thunkDebug.u32(0xF1);
    size_t off = thunkDebug.size();
    thunkDebug.u32(0);
    size_t begin = thunkDebug.size();
    for (size_t i : thunked) {
      size_t rec = thunkDebug.size();
      Bytes b;
      b.u32(0); // parent
      b.u32(0); // end
      b.u32(0); // next
      b.u32(0); // offset
      b.u16(0); // segment
      b.u16(0x10);
      b.u8(0); // ordinal
      b.str("EXP+" + key[i]);
      cvRecord(thunkDebug, 0x1102, b); // S_THUNK32
      thunkDebugRel.push_back(
          {uint32_t(rec + 0x10), thunkSym[i], IMAGE_REL_ARM64_SECREL});
      thunkDebugRel.push_back(
          {uint32_t(rec + 0x14), thunkSym[i], IMAGE_REL_ARM64_SECTION});
      thunkDebug.u16(2);
      thunkDebug.u16(0x0006); // S_END
    }
    thunkDebug.put32(off, thunkDebug.size() - begin);
    thunkDebug.alignTo(2);
  }
  uint16_t numSections = thunked.empty() ? 2 : 5;

  // The object file.
  const uint32_t headers = COFF::Header16Size + numSections * COFF::SectionSize;
  const uint32_t edataPtr = headers;
  const uint32_t relocPtr = alignTo(edataPtr + edata.size(), 2);
  const uint32_t debugPtr = relocPtr + relocs.size() * COFF::RelocationSize;
  const uint32_t thunkPtr = debugPtr + debug.size();
  const uint32_t thunkRelPtr = thunkPtr + thunks.size();
  const uint32_t gfidsPtr = thunkRelPtr + thunkRel.size() * COFF::RelocationSize;
  const uint32_t thunkDebugPtr = gfidsPtr + gfids.size();
  const uint32_t thunkDebugRelPtr = thunkDebugPtr + thunkDebug.size();
  const uint32_t symPtr =
      thunked.empty()
          ? debugPtr + debug.size()
          : thunkDebugRelPtr + thunkDebugRel.size() * COFF::RelocationSize;

  Bytes out;
  out.u16(fileMachine);
  out.u16(numSections);
  out.u32(0xFFFFFFFF);
  out.u32(symPtr);
  out.u32(syms.size());
  out.u16(0);
  out.u16(fileMachine == I386 ? IMAGE_FILE_32BIT_MACHINE : 0);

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
  const uint32_t debugFlags = IMAGE_SCN_CNT_INITIALIZED_DATA |
                              IMAGE_SCN_ALIGN_1BYTES |
                              IMAGE_SCN_MEM_DISCARDABLE | IMAGE_SCN_MEM_READ;
  section(".edata", edata.size(), edataPtr, relocPtr, relocs.size(),
          IMAGE_SCN_CNT_INITIALIZED_DATA | IMAGE_SCN_MEM_READ);
  section(".debug$S", debug.size(), debugPtr, 0, 0, debugFlags);
  if (!thunked.empty()) {
    section(".hexpthk", thunks.size(), thunkPtr, thunkRelPtr, thunkRel.size(),
            IMAGE_SCN_CNT_CODE | IMAGE_SCN_ALIGN_16BYTES |
                IMAGE_SCN_MEM_EXECUTE | IMAGE_SCN_MEM_READ);
    section(".gfids$y", gfids.size(), gfidsPtr, 0, 0,
            IMAGE_SCN_CNT_INITIALIZED_DATA | IMAGE_SCN_ALIGN_4BYTES |
                IMAGE_SCN_MEM_READ);
    section(".debug$S", thunkDebug.size(), thunkDebugPtr, thunkDebugRelPtr,
            thunkDebugRel.size(), debugFlags);
  }
  out.raw(edata.data);
  out.alignTo(2);
  uint16_t type = relocType(fileMachine);
  for (const Reloc &r : relocs) {
    out.u32(r.offset);
    out.u32(r.symbol);
    out.u16(type);
  }
  out.raw(debug.data);
  if (!thunked.empty()) {
    out.raw(thunks.data);
    for (auto [off, sym] : thunkRel) {
      out.u32(off);
      out.u32(sym);
      out.u16(IMAGE_REL_AMD64_REL32);
    }
    out.raw(gfids.data);
    out.raw(thunkDebug.data);
    for (auto [off, sym, t] : thunkDebugRel) {
      out.u32(off);
      out.u32(sym);
      out.u16(t);
    }
  }

  // link.exe keeps 8-character names of its fixed symbols in the symbol
  // record, and moves those of the thunk symbols to the string table.
  Bytes strtab;
  strtab.u32(0);
  for (const Sym &s : syms) {
    if (s.name.size() < COFF::NameSize ||
        (s.name.size() == COFF::NameSize && !s.longFrom8)) {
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
    out.u16(s.type);
    out.u8(s.storageClass);
    out.u8(0);
  }
  strtab.put32(0, strtab.size());
  out.raw(strtab.data);

  std::error_code ec2;
  raw_fd_ostream os(path, ec2, sys::fs::OF_None);
  if (ec2) {
    Err(ctx) << "cannot open " << path << ": " << ec2.message();
    return;
  }
  os << out.data;
}

// link.exe 14.51 (probed): ARM64EC and ARM64X write X.exp (machine ARM64EC,
// the EC exports) and X.a64n.exp (machine ARM64, the native exports, none on
// ARM64EC); both name the CPU ARM64EC in S_COMPILE3.
void writeExportFile(COFFLinkerContext &ctx, SymbolTable &symtab,
                     StringRef path, StringRef dllName) {
  MachineTypes machine = ctx.config.machine;
  if (!isArm64EC(machine)) {
    writeExpObject(ctx, symtab.exports, path, dllName, machine,
                   cvMachine(machine), /*ec=*/false, 0);
    return;
  }
  ArrayRef<Export> native;
  if (machine == ARM64X && ctx.hybridSymtab)
    native = ctx.hybridSymtab->exports;
  uint32_t slots = numFunctions(symtab.exports) + numFunctions(native);
  writeExpObject(ctx, symtab.exports, path, dllName, ARM64EC, 0xF8,
                 /*ec=*/true, slots);
  SmallString<128> nativePath(path);
  sys::path::replace_extension(nativePath, ".a64n.exp");
  writeExpObject(ctx, native, nativePath, dllName, ARM64, 0xF8, /*ec=*/false,
                 slots);
}

} // namespace lld::coff
