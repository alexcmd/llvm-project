//===--- CLAnalyze.h - The /analyze options of clang-cl ---------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_LIB_DRIVER_CLANALYZE_H
#define LLVM_CLANG_LIB_DRIVER_CLANALYZE_H

#include "clang/Basic/LLVM.h"
#include "llvm/ADT/STLFunctionalExtras.h"
#include "llvm/ADT/StringRef.h"
#include <string>

namespace llvm::opt {
class Arg;
class ArgList;
} // namespace llvm::opt

namespace clang::driver {
class Driver;

/// CL-ANALYZE: what the /analyze options of a command line amount to. As in cl
/// (14.51, observed) /analyze is a second pass over each source after its
/// compile, with _PREFAST_ defined: the object is the one of a compile without
/// /analyze. The pass runs the Clang Static Analyzer (Clang.cpp).
struct CLAnalyze {
  bool On = false;
  /// /analyze:only: no compile and no link.
  bool Only = false;
  /// /analyze:quiet: the findings go to the log only.
  bool Quiet = false;
  /// /analyze:WX-: the findings stay warnings under /WX.
  bool NoWX = false;
  /// /analyze:external-: external headers are not analyzed.
  bool NoExternal = false;
  /// /analyze:log:format:sarif; the default is XML.
  bool Sarif = false;
  /// /analyze:log- or /analyze:autolog-.
  bool NoLog = false;
  /// /analyze:autolog and /analyze:autolog:ext: the end of the log's name.
  bool Autolog = false;
  StringRef LogExtension;
  /// /analyze:log: a file for all sources, or a directory.
  StringRef Log;

  /// Whether all sources write to one log.
  bool hasSingleLog() const;
  /// The log for \p Source, empty if none is written: by default next to the
  /// object, t.nativecodeanalysis.xml.
  std::string getLogName(const llvm::opt::ArgList &Args,
                         StringRef Source) const;
};

CLAnalyze getCLAnalyze(const llvm::opt::ArgList &Args);

/// Whether \p A is one of the /analyze options.
bool isCLAnalyzeOption(const llvm::opt::ArgList &Args,
                       const llvm::opt::Arg *A);

/// Reports the /analyze options that are wrong (D8004, D8016, C1049), replace
/// each other (D9025), or have no effect here; \p Unknown gets those cl does
/// not know. Claims them all.
void diagnoseCLAnalyze(
    const Driver &D, const llvm::opt::ArgList &Args,
    llvm::function_ref<void(const llvm::opt::Arg *)> Unknown);

} // namespace clang::driver

#endif
