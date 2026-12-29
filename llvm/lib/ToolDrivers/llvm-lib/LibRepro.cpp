//===- LibRepro.cpp - /linkrepro of llvm-lib ------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "LibRepro.h"
#include "LibDiag.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/Support/ConvertUTF.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/Path.h"

using namespace llvm;

static std::string fullPath(StringRef Path) {
  SmallString<256> Full(Path);
  sys::fs::make_absolute(Full);
  sys::path::remove_dots(Full, /*remove_dot_dot=*/true);
  sys::path::native(Full);
  return std::string(Full);
}

LibRepro::LibRepro(StringRef Path, bool FullPaths, LibDiag &Diag)
    : Dir(Path), FullPaths(FullPaths), Diag(Diag) {
  SmallString<256> Rsp(fullPath(Path));
  if (!FullPaths) {
    Diag.os() << "LINK : creating LINK_REPRO test case in dir '" << Path
              << "'\n";
    sys::path::append(Rsp, "link.rsp");
  }
  std::error_code EC;
  RspFile = std::make_unique<raw_fd_ostream>(Rsp, EC, sys::fs::OF_None);
  if (EC && FullPaths)
    Diag.fatal(1104, "cannot open file '" + Rsp + "'");
  if (EC)
    Diag.fatal(1144, "error with LINK_REPRO var; cannot open '" + Rsp + "'");
  *RspFile << "\xff\xfe";
}

void LibRepro::write(const Twine &Line) {
  SmallVector<UTF16, 256> Units;
  convertUTF8ToUTF16String((Line + "\r\n").str(), Units);
  for (UTF16 Unit : Units) {
    char Bytes[2];
    support::endian::write16le(Bytes, Unit);
    RspFile->write(Bytes, 2);
  }
}

void LibRepro::addOption(StringRef Option) {
  if (!FullPaths)
    write(Option);
}

void LibRepro::addOutput(StringRef Option, StringRef Path) {
  if (!FullPaths)
    write(Option + "\".\\" + sys::path::filename(Path) + "\"");
}

void LibRepro::addInput(StringRef Option, StringRef Path) {
  if (FullPaths) {
    write("\"" + Option + fullPath(Path) + "\"");
    return;
  }
  // The name of the copy: a free one, "a.obj", "a.2.obj", "a.3.obj", ...
  const StringRef Name = sys::path::filename(Path);
  SmallString<256> Copy;
  for (unsigned I = 1; I == 1 || sys::fs::exists(Copy); ++I) {
    Copy = Dir;
    if (I == 1)
      sys::path::append(Copy, Name);
    else
      sys::path::append(Copy, sys::path::stem(Name) + "." + Twine(I) +
                                  sys::path::extension(Name));
  }
  Diag.os() << "Copying: " << Path << "\n";
  if (sys::fs::copy_file(Path, Copy))
    Diag.fatal(1104, "cannot open file '" + Copy + "'");
  write("\"" + Option + ".\\" + sys::path::filename(Copy) + "\"");
}
