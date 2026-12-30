//===- COFFExportFile.cpp - link.exe-style export (.exp) files ------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The export file (.exp) written beside the import library, in the layout
// link.exe 14.51 writes (measured on its output for x64 and x86; the linker
// identity and the paths are the tool's own). Shared by lld-link and llvm-lib
// (moved from lld/COFF/ExpFile.cpp, F224):
//
// A COFF object with two sections and TimeDateStamp COFFExpFileInfo::TimeStamp.
//
// .edata (IMAGE_SCN_CNT_INITIALIZED_DATA | MEM_READ): the export directory
// (the same TimeDateStamp, Base, NumberOfFunctions, NumberOfNames), then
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
// writeCOFFExportFile below.
//
//===----------------------------------------------------------------------===//

#include "llvm/Object/COFFExportFile.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/ADT/Twine.h"
#include "llvm/BinaryFormat/COFF.h"
#include "llvm/IR/Mangler.h"
#include "llvm/Object/COFFImportFile.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/Format.h"
#include "llvm/Support/MathExtras.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/SHA256.h"
#include "llvm/Support/raw_ostream.h"
#include <array>
#include <limits>
#include <set>

using namespace llvm;
using namespace llvm::COFF;
using namespace llvm::support;

namespace llvm {
namespace object {

static constexpr MachineTypes I386 = IMAGE_FILE_MACHINE_I386;
static constexpr MachineTypes ARMNT = IMAGE_FILE_MACHINE_ARMNT;
static constexpr MachineTypes ARM64 = IMAGE_FILE_MACHINE_ARM64;
static constexpr MachineTypes ARM64EC = IMAGE_FILE_MACHINE_ARM64EC;
static constexpr MachineTypes ARM64X = IMAGE_FILE_MACHINE_ARM64X;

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
// of a code export, "#name"; otherwise the exported name (an EXPORTAS
// export: its own name; link.exe and lib.exe 14.51, probed).
static std::string ecKey(const COFFExpExport *e, bool ec) {
  const std::string &name =
      e->LayoutName.empty() ? e->ExportName : e->LayoutName;
  if (ec && !e->Data && !e->Constant && e->ForwardTo.empty())
    if (std::optional<std::string> m = getArm64ECMangledFunctionName(name))
      return *m;
  return name;
}

// The order of the export records: lib.exe 14.51 (measured) for /DEF with objects on x86 compares the names without their leading underscore and lists "a=b" with a decorated b after all others.
static std::string nameOrderKey(const COFFExpExport &E, bool ec,
                                MachineTypes machine, bool linkDefObjects) {
  std::string K = ecKey(&E, ec);
  if (!linkDefObjects || machine != I386)
    return K;
  StringRef Sym(E.SymbolName);
  bool Late = E.ForwardTo.empty() && Sym != StringRef(K) &&
              Sym != StringRef("_" + K) &&
              (Sym.starts_with("?") || Sym.starts_with("@") ||
               Sym.contains('@'));
  StringRef S(K);
  S = S.drop_front(S.starts_with("_") ? 1 : 0);
  return Late ? "\x7e" + S.str() : S.str();
}

static uint32_t numFunctions(ArrayRef<COFFExpExport> exports) {
  uint32_t base = 0, maxOrd = 0;
  for (const COFFExpExport &e : exports) {
    base = base ? std::min<uint32_t>(base, e.Ordinal) : e.Ordinal;
    maxOrd = std::max<uint32_t>(maxOrd, e.Ordinal);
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
static Error writeExpObject(const COFFExpFileInfo &info,
                            ArrayRef<COFFExpExport> exports, StringRef path,
                            StringRef dllName, MachineTypes fileMachine,
                            uint16_t cvCpu, bool ec, uint32_t rgpvSlots,
                            StringRef directives, uint32_t emptyBase,
                            uint32_t emptyNumFuncs) {
  std::vector<const COFFExpExport *> exps; // name order
  for (const COFFExpExport &e : exports)
    exps.push_back(&e);
  std::vector<std::string> key(exps.size());
  for (size_t i = 0; i < exps.size(); ++i)
    key[i] = ecKey(exps[i], ec);
  std::vector<size_t> keyOrder(exps.size());
  for (size_t i = 0; i < exps.size(); ++i)
    keyOrder[i] = i;
  // lib.exe 14.51 (measured) for /DEF with objects on x86: exports by the name without its leading underscore, "a=b" with a decorated b last.
  auto orderKey = [&](size_t I) {
    return nameOrderKey(*exps[I], ec, fileMachine, info.LinkDefObjects);
  };
  llvm::stable_sort(keyOrder, [&](size_t a, size_t b) {
    return orderKey(a) < orderKey(b);
  });

  uint32_t base = 0, maxOrd = 0, numNames = 0;
  for (const COFFExpExport *e : exps) {
    base = base ? std::min<uint32_t>(base, e->Ordinal) : e->Ordinal;
    maxOrd = std::max<uint32_t>(maxOrd, e->Ordinal);
    if (!e->Noname)
      ++numNames;
  }
  if (!base)
    base = 1;
  uint32_t numFuncs = exps.empty() ? 0 : maxOrd - base + 1;
  if (exps.empty() && emptyBase) {
    base = emptyBase;
    numFuncs = emptyNumFuncs;
  }
  rgpvSlots = std::max(rgpvSlots, numFuncs);

  // .edata
  const uint32_t rgpv = 40;
  const uint32_t rgszName = rgpv + 4 * rgpvSlots;
  const uint32_t rgwOrd = rgszName + 4 * numNames;
  const uint32_t szName = rgwOrd + 2 * numNames;
  Bytes edata;
  edata.zeros(szName);
  edata.put32(4, info.TimeStamp);
  edata.put32(0x10, base);
  edata.put32(0x14, numFuncs);
  edata.put32(0x18, numNames);
  edata.str(dllName);
  std::vector<uint32_t> nameOff(exps.size()), fwdOff(exps.size());
  for (size_t i : keyOrder) {
    if (!exps[i]->Noname) {
      nameOff[i] = edata.size();
      edata.str(exps[i]->ExportName);
    }
    if (!exps[i]->ForwardTo.empty()) {
      fwdOff[i] = edata.size();
      edata.str(exps[i]->ForwardTo);
    }
  }
  for (size_t i = 0, n = 0; i < exps.size(); ++i)
    if (!exps[i]->Noname)
      edata.put16(rgwOrd + 2 * n++, exps[i]->Ordinal - base);

  auto internalName = [&](const COFFExpExport *e) -> std::string {
    StringRef n = e->SymbolName;
    if (ec && !e->Data && !e->Constant)
      if (std::optional<std::string> m = getArm64ECMangledFunctionName(n))
        return *m;
    return n.str();
  };
  auto isThunked = [&](const COFFExpExport *e) {
    return ec && !e->Data && !e->Constant && e->ForwardTo.empty();
  };

  // Symbols.
  std::vector<Sym> syms;
  syms.push_back({"@comp.id", (0x0100u << 16) | OpenRTLinkVersion[2], -1,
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
  std::vector<uint32_t> nameSym, targetSym(exps.size()), thunkSym(exps.size());
  for (size_t i = 0; i < exps.size(); ++i) {
    if (exps[i]->Noname)
      continue;
    nameSym.push_back(syms.size());
    std::string n;
    raw_string_ostream(n) << "$N" << format("%05u", exps[i]->Ordinal);
    syms.push_back({n, nameOff[i], 1, IMAGE_SYM_CLASS_STATIC});
  }
  for (size_t i : keyOrder) {
    targetSym[i] = syms.size();
    if (!exps[i]->ForwardTo.empty())
      syms.push_back(
          {exps[i]->ForwarderSymbol, fwdOff[i], 1, IMAGE_SYM_CLASS_STATIC});
    else
      syms.push_back({internalName(exps[i]), 0, 0, IMAGE_SYM_CLASS_EXTERNAL});
  }
  std::vector<size_t> thunked;
  for (size_t i : keyOrder)
    if (isThunked(exps[i])) {
      thunkSym[i] = syms.size();
      Sym s{"EXP+" + key[i], uint32_t(0x10 * thunked.size()),
            int16_t(directives.empty() ? 3 : 4), IMAGE_SYM_CLASS_EXTERNAL};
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
    relocs.push_back({rgpv + 4 * (exps[i]->Ordinal - base),
                      isThunked(exps[i]) ? thunkSym[i] : targetSym[i]});
    if (!exps[i]->Noname) {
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
    for (uint16_t v : OpenRTLinkVersion)
      b.u16(v); // back-end version
    b.str(OpenRTLinkIdentity);
    cvRecord(debug, 0x113C, b); // S_COMPILE3
  }
  {
    SmallString<128> cwd;
    if (sys::fs::current_path(cwd))
      cwd.clear();
    std::string argv0 = info.Argv0.empty() ? "lld-link" : info.Argv0;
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
    const COFFExpExport *e = exps[i];
    uint16_t flags = 0;
    if (e->Data)
      flags |= 0x2;
    if (e->Private)
      flags |= 0x4;
    if (e->Noname)
      flags |= 0x8;
    if (e->ExplicitOrdinal)
      flags |= 0x10;
    if (!e->ForwardTo.empty())
      flags |= 0x20;
    Bytes b;
    b.u16(e->Ordinal);
    b.u16(flags);
    b.str(internalName(e));
    cvRecord(debug, 0x1138, b); // S_EXPORT
  }
  debug.put32(lenOff, debug.size() - start);
  if (!info.DefFile.empty()) {
    ErrorOr<std::unique_ptr<MemoryBuffer>> def = MemoryBuffer::getFile(
        info.DefFile, /*IsText=*/false, /*RequiresNullTerminator=*/false);
    if (def) {
      SmallString<128> defPath(info.DefFile);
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
    static const uint8_t code[] = {0x48, 0x8b, 0xc4, 0x48, 0x89,
                                   0x58, 0x20, 0x55, 0x5d, 0xe9};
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
  // The .def's directives (link.exe and lib.exe 14.51, probed): .drectve
  // after the first .debug$S, its data after that section's, padded to 2.
  std::string drectve;
  if (!directives.empty())
    drectve = "\xEF\xBB\xBF" + directives.str();
  uint16_t numSections = (thunked.empty() ? 2 : 5) + (drectve.empty() ? 0 : 1);

  // The object file.
  const uint32_t headers = COFF::Header16Size + numSections * COFF::SectionSize;
  const uint32_t edataPtr = headers;
  const uint32_t relocPtr = alignTo(edataPtr + edata.size(), 2);
  const uint32_t debugPtr = relocPtr + relocs.size() * COFF::RelocationSize;
  const uint32_t drectvePtr = debugPtr + debug.size();
  const uint32_t afterDrectve =
      drectve.empty() ? drectvePtr : alignTo(drectvePtr + drectve.size(), 2);
  const uint32_t thunkPtr = afterDrectve;
  const uint32_t thunkRelPtr = thunkPtr + thunks.size();
  const uint32_t gfidsPtr =
      thunkRelPtr + thunkRel.size() * COFF::RelocationSize;
  const uint32_t thunkDebugPtr = gfidsPtr + gfids.size();
  const uint32_t thunkDebugRelPtr = thunkDebugPtr + thunkDebug.size();
  const uint32_t symPtr =
      thunked.empty()
          ? afterDrectve
          : thunkDebugRelPtr + thunkDebugRel.size() * COFF::RelocationSize;

  Bytes out;
  out.u16(fileMachine);
  out.u16(numSections);
  out.u32(info.TimeStamp);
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
  if (!drectve.empty())
    section(".drectve", drectve.size(), drectvePtr, 0, 0, IMAGE_SCN_LNK_INFO);
  if (!thunked.empty()) {
    section(".hexpthk", thunks.size(), thunkPtr, thunkRelPtr, thunkRel.size(),
            IMAGE_SCN_CNT_CODE | IMAGE_SCN_GPREL | IMAGE_SCN_ALIGN_16BYTES |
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
  if (!drectve.empty()) {
    out.raw(drectve);
    out.alignTo(2);
  }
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
  if (ec2)
    return createStringError(ec2, "cannot open " + path + ": " + ec2.message());
  os << out.data;
  return Error::success();
}

// link.exe 14.51 (probed): ARM64EC and ARM64X write X.exp (machine ARM64EC,
// the EC exports) and X.a64n.exp (machine ARM64, the native exports, none on
// ARM64EC); both name the CPU ARM64EC in S_COMPILE3.
Error writeCOFFExportFile(StringRef path, StringRef dllName,
                          ArrayRef<COFFExpExport> exports,
                          ArrayRef<COFFExpExport> native, MachineTypes machine,
                          const COFFExpFileInfo &info) {
  if (!isArm64EC(machine))
    return writeExpObject(info, exports, path, dllName, machine,
                          cvMachine(machine), /*ec=*/false, 0, info.Directives,
                          0, 0);
  uint32_t slots = numFunctions(exports) + numFunctions(native);
  if (Error e = writeExpObject(info, exports, path, dllName, ARM64EC, 0xF8,
                               /*ec=*/true, slots, info.Directives, 0, 0))
    return e;
  // Without native exports X.a64n.exp's directory spans the explicit
  // ordinals of the EC exports (base 3 and 5 functions for @3 and @7; 1 and
  // 0 without one; link.exe and lib.exe 14.51, probed).
  uint32_t lo = 0, hi = 0;
  for (const COFFExpExport &e : exports)
    if (e.ExplicitOrdinal) {
      lo = lo ? std::min<uint32_t>(lo, e.Ordinal) : e.Ordinal;
      hi = std::max<uint32_t>(hi, e.Ordinal);
    }
  SmallString<128> nativePath(path);
  sys::path::replace_extension(nativePath, ".a64n.exp");
  return writeExpObject(info, native, nativePath, dllName, ARM64, 0xF8,
                        /*ec=*/false, slots, "", lo, lo ? hi - lo + 1 : 0);
}

std::string getCOFFExpDirectives(const COFFModuleDefinition &def) {
  std::string s;
  raw_string_ostream os(s);
  if (!def.OutputFile.empty()) {
    if (def.IsDll)
      os << " /DLL";
    os << " /OUT:";
    if (StringRef(def.OutputFile).contains(' '))
      os << '"' << def.OutputFile << '"';
    else
      os << def.OutputFile;
  }
  if (def.ImageBase)
    os << " /BASE:0x" << utohexstr(def.ImageBase, /*LowerCase=*/true);
  for (const auto &[name, letters] : def.Sections)
    os << " /SECTION:" << name << "," << letters;
  if (def.StackReserve) {
    os << " /STACK:" << def.StackReserve;
    if (def.StackCommit)
      os << "," << def.StackCommit;
  }
  if (def.HeapReserve) {
    os << " /HEAP:" << def.HeapReserve;
    if (def.HeapCommit)
      os << "," << def.HeapCommit;
  }
  if (def.MajorImageVersion || def.MinorImageVersion)
    os << " /VERSION:" << def.MajorImageVersion << "." << def.MinorImageVersion;
  return s;
}

Error assignCOFFExportOrdinals(MutableArrayRef<COFFExpExport> exports,
                               bool ec, MachineTypes machine,
                               bool linkDefObjects) {
  uint32_t base = 0;
  std::set<uint32_t> used;
  for (COFFExpExport &e : exports) {
    e.ExplicitOrdinal = e.Ordinal != 0;
    if (e.Ordinal) {
      used.insert(e.Ordinal);
      base = base ? std::min<uint32_t>(base, e.Ordinal) : e.Ordinal;
    }
  }
  std::vector<COFFExpExport *> order;
  for (COFFExpExport &e : exports)
    order.push_back(&e);
  llvm::stable_sort(order, [&](const COFFExpExport *a, const COFFExpExport *b) {
    return nameOrderKey(*a, ec, machine, linkDefObjects) <
           nameOrderKey(*b, ec, machine, linkDefObjects);
  });
  // From the lowest explicit ordinal, or lower if they do not all fit then
  // (a @65535, b: b is 65534; lib.exe 14.51, probed).
  uint32_t next = base ? base : 1;
  if (exports.size() <= 0xFFFF)
    next = std::min<uint32_t>(next, 0x10000 - exports.size());
  for (COFFExpExport *e : order) {
    if (e->Ordinal)
      continue;
    while (used.count(next))
      ++next;
    if (next > std::numeric_limits<uint16_t>::max())
      return createStringError(inconvertibleErrorCode(),
                               "too many exported symbols (got " + Twine(next) +
                                   ", max 65535)");
    e->Ordinal = next;
    used.insert(next);
  }
  return Error::success();
}
} // namespace object
} // namespace llvm
