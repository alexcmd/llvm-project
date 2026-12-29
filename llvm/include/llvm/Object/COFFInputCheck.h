//===- COFFInputCheck.h - link.exe's checks of a corrupt input -*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The fatal errors link.exe and lib.exe 14.51 give for an input that is not a
// usable COFF object (measured, F234):
//   x.obj : fatal error LNK1107: invalid or corrupt file: cannot read at 0x114
//   x.obj : fatal error LNK1106: invalid file or disk full: cannot seek to
//   0x23B
//   x.obj : fatal error LNK1136: invalid or corrupt file
// LNK1107: the file ends inside the file header or the section table; the
// address is the file size; for an image (.dll, .exe) the end of its section
// table. LNK1136: an empty file or an unknown machine type.
// LNK1106: the file ends before the end of the symbol table.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_OBJECT_COFFINPUTCHECK_H
#define LLVM_OBJECT_COFFINPUTCHECK_H

#include "llvm/ADT/StringExtras.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/BinaryFormat/COFF.h"
#include "llvm/Support/Endian.h"
#include <optional>
#include <string>

namespace llvm {
namespace object {

struct COFFInputError {
  unsigned Code; ///< LNK number.
  std::string Text;
};

/// Returns the error for Buf, or none if its header, section table and symbol
/// table fit. Machine type 0 (.res, import and /GL objects, /bigobj) is not
/// judged.
inline std::optional<COFFInputError> checkCOFFInput(StringRef Buf) {
  using namespace support::endian;
  const uint64_t Size = Buf.size();
  auto CannotRead = [&] {
    return COFFInputError{1107, "invalid or corrupt file: cannot read at 0x" +
                                    utohexstr(Size)};
  };
  if (!Size)
    return COFFInputError{1136, "invalid or corrupt file"};
  if (Size < COFF::Header16Size)
    return CannotRead();
  const char *P = Buf.data();
  // An image: the address is the end of its section table.
  if (Buf.starts_with("MZ") && Size >= 64) {
    const uint64_t PE = read32le(P + 60);
    if (PE + 4 + COFF::Header16Size <= Size &&
        Buf.substr(PE).starts_with(StringRef("PE\0\0", 4)))
      return COFFInputError{
          1107,
          "invalid or corrupt file: cannot read at 0x" +
              utohexstr(PE + 4 + COFF::Header16Size + read16le(P + PE + 20) +
                        read16le(P + PE + 6) * COFF::SectionSize)};
  }
  const uint16_t Machine = read16le(P);
  if (Machine == COFF::IMAGE_FILE_MACHINE_UNKNOWN)
    return std::nullopt;
  const uint64_t NumSections = read16le(P + 2);
  const uint64_t SymbolTable = read32le(P + 8);
  const uint64_t NumSymbols = read32le(P + 12);
  const uint64_t OptHeader = read16le(P + 16);
  if (COFF::Header16Size + OptHeader + NumSections * COFF::SectionSize > Size)
    return CannotRead();
  switch (Machine) {
  case COFF::IMAGE_FILE_MACHINE_I386:
  case COFF::IMAGE_FILE_MACHINE_AMD64:
  case COFF::IMAGE_FILE_MACHINE_ARMNT:
  case COFF::IMAGE_FILE_MACHINE_ARM64:
  case COFF::IMAGE_FILE_MACHINE_ARM64EC:
  case COFF::IMAGE_FILE_MACHINE_ARM64X:
  case COFF::IMAGE_FILE_MACHINE_R4000:
    break;
  default:
    return COFFInputError{1136, "invalid or corrupt file"};
  }
  const uint64_t SymbolEnd = SymbolTable + NumSymbols * COFF::Symbol16Size;
  if (SymbolTable && SymbolEnd > Size)
    return COFFInputError{1106, "invalid file or disk full: cannot seek to 0x" +
                                    utohexstr(SymbolEnd)};
  return std::nullopt;
}

} // namespace object
} // namespace llvm

#endif
