//===- LinkDefFile.h - link.exe's checks of a .def file ---------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Shared by llvm-lib and lld-link: link.exe and lib.exe 14.51 read a .def file
// alike (measured, F234 and F220).
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TOOLDRIVERS_LLVM_LIB_LINKDEFFILE_H
#define LLVM_TOOLDRIVERS_LLVM_LIB_LINKDEFFILE_H

#include "llvm/ADT/StringRef.h"
#include "llvm/ADT/Twine.h"
#include "llvm/Support/Compiler.h"
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace llvm {

/// Where the messages go: "<Where> : warning LNK<Code>: <Text>".
class LinkDefDiag {
public:
  virtual ~LinkDefDiag() = default;
  virtual void warn(unsigned Code, const Twine &Text, StringRef Where) = 0;
  [[noreturn]] virtual void fatal(unsigned Code, const Twine &Text,
                                  StringRef Where) = 0;
};

/// The number after "@" as link.exe reads it: an optional sign, then digits;
/// the rest is ignored and the value has 32 bits ("1x", "1.5", "+1" and
/// "4294967297" are 1). 0 if it is no ordinal, 1 to 65535 (LNK1119).
LLVM_ABI uint16_t parseLinkOrdinal(StringRef Text);

/// Reads a .def line by line and gives link.exe's messages, "<path>(<line>)":
///   warning LNK4017: FOO statement not supported for the target platform;
///   ignored
///   warning LNK4087: CONSTANT keyword is obsolete; use DATA
///   fatal error LNK1118: syntax error in 'b' statement
///   fatal error LNK1119: invalid ordinal number '0'
///   fatal error LNK1229: Commit size greater than reserve size in 'HEAPSIZE'
/// Returns the text for parseCOFFModuleDefinition: without the statements
/// that are ignored, exports in the spelling that parser reads. Sections gets
/// the SECTIONS statements: a name and its /SECTION letters.
LLVM_ABI std::string checkLinkDefFile(
    StringRef Text, StringRef Path, LinkDefDiag &Diag,
    std::vector<std::pair<std::string, std::string>> &Sections);

} // namespace llvm

#endif
