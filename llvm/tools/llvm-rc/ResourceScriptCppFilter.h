//===-- ResourceScriptCppFilter.h ------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===---------------------------------------------------------------------===//
//
// This filters the input to llvm-rc for preprocessor markers, removing
// preprocessing directives that a preprocessor can output or leave behind.
//
// It also filters out any contribution from files named *.h or *.c, based
// on preprocessor line markers. When preprocessing RC files, the included
// headers can leave behind C declarations, that RC doesn't understand.
// Rc.exe simply discards anything that comes from files named *.h or *.h.
//
// https://msdn.microsoft.com/en-us/library/windows/desktop/aa381033(v=vs.85).aspx
//
//===---------------------------------------------------------------------===//

#ifndef LLVM_TOOLS_LLVMRC_RESOURCESCRIPTCPPFILTER_H
#define LLVM_TOOLS_LLVMRC_RESOURCESCRIPTCPPFILTER_H

#include "llvm/ADT/StringRef.h"

#include <string>
#include <utility>
#include <vector>

namespace llvm {

/// openrt RC-PRAGMA-CODEPAGE: when \p CodePages is given, each
/// "#pragma code_page(N)" is recorded as (offset in the result, N);
/// code_page(DEFAULT) records -1.
///
/// openrt RC-MESSAGES: when \p Lines is given, it gets for each kept line
/// (offset in the result, file, line number), from the line markers of the
/// preprocessor (\p File, line 1, before the first marker).
struct SourceLine {
  size_t Offset;
  std::string File;
  unsigned Line;
};

/// openrt RC-MESSAGES: an error in a "#pragma code_page" (\p Line from 1; a
/// fatal one ends the run).
struct CodePageError {
  std::string File;
  unsigned Line;
  unsigned Code;
  std::string Text;
  bool Fatal;
};
std::string
filterCppOutput(StringRef Input,
                std::vector<std::pair<size_t, int>> *CodePages = nullptr,
                std::vector<SourceLine> *Lines = nullptr, StringRef File = "",
                std::vector<CodePageError> *Errors = nullptr);

} // namespace llvm

#endif
