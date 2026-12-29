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

/// Checks the symbol directory of an archive, as link.exe 14.51 does when it
/// searches the library (measured, F220):
///   x.lib : fatal error LNK1107: invalid or corrupt file: cannot read at 0x14
///   x.lib : fatal error LNK1106: invalid file or disk full: cannot seek to
///   0x5E
///   x.lib : fatal error LNK1127: library is corrupt
///   x.lib : warning LNK4003: invalid library format; library ignored
/// LNK1107: a member header is cut; LNK1106: the first directory is cut;
/// LNK1127: the second one is, or a count in either does not fit; LNK4003:
/// there is no directory. Thin archives, archives of another kind and an
/// archive of nothing but the magic are not judged.
inline std::optional<COFFInputError> checkCOFFArchive(StringRef Buf) {
  using namespace support::endian;
  const uint64_t Size = Buf.size(), Header = 60;
  const COFFInputError Corrupt{1127, "library is corrupt"};
  auto CannotRead = [&] {
    return COFFInputError{1107, "invalid or corrupt file: cannot read at 0x" +
                                    utohexstr(Size)};
  };
  auto MemberSize = [&](uint64_t Offset, uint64_t &N) {
    return !Buf.substr(Offset + 48, 10).rtrim(' ').getAsInteger(10, N);
  };
  // Whether Text holds N strings that end with a NUL.
  auto HasStrings = [](StringRef Text, uint64_t N) {
    for (; N; --N) {
      size_t End = Text.find('\0');
      if (End == StringRef::npos)
        return false;
      Text = Text.drop_front(End + 1);
    }
    return true;
  };
  uint64_t Offset = 8, N;
  if (!Buf.starts_with("!<arch>\n") || Size == Offset)
    return std::nullopt;
  if (Offset + Header > Size)
    return CannotRead();
  StringRef Name = Buf.substr(Offset, 16).rtrim(' ');
  if (Name == "/SYM64/" || Name.starts_with("__.SYMDEF") ||
      Name.starts_with("#1/"))
    return std::nullopt;
  if (Name != "/")
    return COFFInputError{4003, "invalid library format; library ignored"};
  if (!MemberSize(Offset, N))
    return Corrupt;
  StringRef First = Buf.substr(Offset + Header, N);
  Offset += Header + N;
  if (Offset > Size)
    return COFFInputError{1106, "invalid file or disk full: cannot seek to 0x" +
                                    utohexstr(Offset + (N & 1))};
  Offset += N & 1;
  if (First.size() < 4 || read32be(First.data()) > (First.size() - 4) / 4)
    return Corrupt;
  if (Offset < Size && Offset + Header > Size)
    return CannotRead();
  // The member after the directories, or after the long names: its header.
  auto CheckNext = [&]() -> std::optional<COFFInputError> {
    if (Offset < Size && Offset + Header > Size)
      return CannotRead();
    uint64_t Long = 0;
    if (Offset < Size && Buf.substr(Offset, 16).rtrim(' ') == "//" &&
        MemberSize(Offset, Long)) {
      Offset += Header + Long + (Long & 1);
      if (Offset < Size && Offset + Header > Size)
        return CannotRead();
    }
    return std::nullopt;
  };
  // One directory: the GNU format.
  if (Offset >= Size || Buf.substr(Offset, 16).rtrim(' ') != "/") {
    const uint64_t Symbols = read32be(First.data());
    if (!HasStrings(First.drop_front(4 + 4 * Symbols), Symbols))
      return Corrupt;
    return CheckNext();
  }
  if (!MemberSize(Offset, N) || Offset + Header + N > Size || N < 8)
    return Corrupt;
  StringRef Second = Buf.substr(Offset + Header, N);
  const uint64_t Members = read32le(Second.data());
  if (Members > (N - 8) / 4)
    return Corrupt;
  Second = Second.drop_front(4 + 4 * Members);
  const uint64_t Symbols = read32le(Second.data());
  if (Symbols > (Second.size() - 4) / 2 ||
      !HasStrings(Second.drop_front(4 + 2 * Symbols), Symbols))
    return Corrupt;
  Offset += Header + N + (N & 1);
  return CheckNext();
}

} // namespace object
} // namespace llvm

#endif
