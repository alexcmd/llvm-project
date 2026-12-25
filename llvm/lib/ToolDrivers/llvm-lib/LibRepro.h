//===- LibRepro.h - /linkrepro of llvm-lib ----------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// LINK_REPRO of lib.exe 14.51 (measured, F247): /linkrepro:<dir> copies the
// inputs to an existing directory and writes link.rsp there, with the options
// and the names of the copies; /linkreprofullpathrsp:<file> writes only a
// response file, with the full paths. Both are UTF-16 with a mark. lib.exe also
// writes env.setting, the whole environment; that can hold secrets and is left
// out.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_LIB_TOOLDRIVERS_LLVM_LIB_LIBREPRO_H
#define LLVM_LIB_TOOLDRIVERS_LLVM_LIB_LIBREPRO_H

#include "llvm/ADT/StringRef.h"
#include "llvm/ADT/Twine.h"
#include "llvm/Support/raw_ostream.h"
#include <memory>
#include <string>

namespace llvm {

class LibDiag;

class LibRepro {
public:
  /// Creates the response file: \p Dir\link.rsp, or with \p FullPaths the
  /// file \p Path.
  LibRepro(StringRef Path, bool FullPaths, LibDiag &Diag);

  /// An option that names no file, as it was given.
  void addOption(StringRef Option);
  /// /out: or /list: and its file, of which the name is written.
  void addOutput(StringRef Option, StringRef Path);
  /// An input, with /def: before it or nothing. It is copied.
  void addInput(StringRef Option, StringRef Path);
  /// Closes the response file.
  void finish() { RspFile.reset(); }

private:
  void write(const Twine &Line);

  std::string Dir;
  bool FullPaths;
  LibDiag &Diag;
  std::unique_ptr<raw_fd_ostream> RspFile;
};

} // namespace llvm

#endif
