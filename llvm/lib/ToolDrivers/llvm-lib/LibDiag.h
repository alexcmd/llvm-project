//===- LibDiag.h - lib.exe style messages of llvm-lib -----------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Messages as lib.exe 14.51 writes them (measured, F234): on stdout,
//   LINK : fatal error LNK1181: cannot open input file 'x.obj'
//   a.obj : warning LNK4006: a already defined in b.obj; second definition
//   ignored
// A fatal error ends the run with its number as the exit code. A warning under
// /WX (or listed in /WX:nnnn) prints as a warning, then
//   LINK : error LNK1218: warning treated as error; no output file generated
// and ends the run with the warning's number.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TOOLDRIVERS_LLVM_LIB_LIBDIAG_H
#define LLVM_LIB_TOOLDRIVERS_LLVM_LIB_LIBDIAG_H

#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/ADT/Twine.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/ToolDrivers/llvm-lib/LinkDefFile.h"

namespace llvm {

class LibDiag : public LinkDefDiag {
public:
  /// OS is stdout with CRLF line ends (CRLFOStream).
  explicit LibDiag(raw_ostream &OS) : OS(OS) {}

  /// /WX, /WX:NO and /WX:nnnn: the last one sets the mode, the numbers of
  /// every /WX:nnnn add up (addWarningAsError).
  enum class WXMode { Off, All, Listed };
  void setWXMode(WXMode M) { Mode = M; }
  void addWarningAsError(unsigned Code) { AsError.insert(Code); }

  /// /IGNORE:nnnn.
  void ignoreWarning(unsigned Code) { Ignored.insert(Code); }

  /// "<Where> : warning LNK<Code>: <Text>". Does not return if /WX applies.
  void warn(unsigned Code, const Twine &Text,
            StringRef Where = "LINK") override;

  /// "<Where> : error LNK<Code>: <Text>"; the run goes on.
  void error(unsigned Code, const Twine &Text, StringRef Where = "LINK");

  /// "<Where> : fatal error LNK<Code>: <Text>", exit code <Code>.
  [[noreturn]] void fatal(unsigned Code, const Twine &Text,
                          StringRef Where = "LINK") override;

  /// For output that is not a message ("Creating library", /VERBOSE, /LIST).
  raw_ostream &os() { return OS; }

private:
  raw_ostream &OS;
  WXMode Mode = WXMode::Off;
  DenseSet<unsigned> AsError, Ignored;
};

} // namespace llvm

#endif
