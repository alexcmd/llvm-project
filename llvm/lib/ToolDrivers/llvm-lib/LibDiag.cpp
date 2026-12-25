//===- LibDiag.cpp - lib.exe style messages of llvm-lib -------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "LibDiag.h"
#include <cstdlib>

using namespace llvm;

void LibDiag::warn(unsigned Code, const Twine &Text, StringRef Where) {
  // LNK4017 and LNK4044 print under /IGNORE too (measured).
  if (Ignored.contains(Code) && Code != 4017 && Code != 4044)
    return;
  OS << Where << " : warning LNK" << Code << ": " << Text << "\n";
  if (Mode == WXMode::All ||
      (Mode == WXMode::Listed && AsError.contains(Code))) {
    OS << "LINK : error LNK1218: warning treated as error; no output file "
          "generated\n";
    OS.flush();
    std::exit(Code);
  }
}

void LibDiag::error(unsigned Code, const Twine &Text, StringRef Where) {
  OS << Where << " : error LNK" << Code << ": " << Text << "\n";
}

void LibDiag::fatal(unsigned Code, const Twine &Text, StringRef Where) {
  OS << Where << " : fatal error LNK" << Code << ": " << Text << "\n";
  OS.flush();
  std::exit(Code);
}
