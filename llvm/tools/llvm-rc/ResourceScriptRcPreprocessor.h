//===-- ResourceScriptRcPreprocessor.h --------------------------*- C++-*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===---------------------------------------------------------------------===//
//
// openrt RC-PREPROCESSOR: reading and preprocessing a script in the rc mode,
// as rc.exe 10.0.26100 does it (all observed, mostly through "rc /p").
//
// Nothing is rewritten for a C preprocessor: strings, tabs, carriage returns,
// quotes in inactive or comment text, the code page of each file and the
// search for headers follow rc.exe, whose rules are not those of C (a string
// may go on over lines; "#pragma code_page" in a comment counts for reading
// the script; a header is looked for next to its includers, then in the
// current directory; ...). There are three steps, and the text is Unicode from
// the first one on, so no later step sees a lead byte:
//  1. readScript: the bytes of the script to text, line by line. The code page
//     is /c or the last "#pragma code_page" line, also one in an inactive block
//     or comment. Carriage returns and white space in front of a line are
//     dropped, tabs expanded, empty lines replaced by "#line".
//  2. preprocess: directives and macros. An included file is converted as a
//     whole, in the code page of the last *active* pragma when it is opened,
//     and nothing else is done to its text.
//  3. readPreprocessed: the lines that are statements, where they come from
//     and the code page for escapes and narrow strings.
// Text is UTF-8 (lone surrogates of UTF-16 scripts are kept as three bytes).
//
//===---------------------------------------------------------------------===//

#ifndef LLVM_TOOLS_LLVMRC_RESOURCESCRIPTRCPREPROCESSOR_H
#define LLVM_TOOLS_LLVMRC_RESOURCESCRIPTRCPREPROCESSOR_H

#include "llvm/ADT/STLFunctionalExtras.h"
#include "llvm/ADT/StringRef.h"

#include <string>
#include <utility>
#include <vector>

namespace llvm {
namespace rc {

/// The line break of a splice that stays in a string (a newline without the
/// carriage return before it in the text of rc.exe); no byte of UTF-8.
constexpr char SpliceBreak = '\xFF';

struct RcPreprocessorOptions {
  /// The script as it was given, for messages.
  std::string File;
  int CodePage = 1252;
  /// /8: "#pragma code_page" is an error.
  bool Utf8Only = false;
  /// /d (NAME or NAME=value) and /u, in order.
  std::vector<std::string> Defines, Undefines;
  /// The directories for headers after the ones of the includers: /i, then
  /// %INCLUDE%.
  std::vector<std::string> IncludeDirs;
  /// The file that a name in the virtual directory of a header overlay stands
  /// for; "" for another name.
  function_ref<std::string(StringRef)> OverlayFile;
  /// -no-preprocess: directives other than "#line" and "#pragma code_page"
  /// are ignored.
  bool NoPreprocess = false;
  /// Called for every file that is read, with its name.
  function_ref<void(StringRef)> OnRead;
  /// The text so far, before the exit after an error ("rc /p" writes it).
  function_ref<void(StringRef)> OnErrors;
  /// The exit, after an error.
  function_ref<void(int)> Exit;
};

/// Where a line of the script's text comes from: its offset and the file and
/// line of its first character.
struct SourceLine {
  size_t Offset;
  std::string File;
  unsigned Line;
};

struct RcScript {
  /// The statements.
  std::string Text;
  /// Where lines of the text come from.
  std::vector<SourceLine> Lines;
  /// "#pragma code_page" for the text from an offset on.
  std::vector<std::pair<size_t, int>> CodePages;
};

/// Reads and preprocesses a script (its bytes). The result is the text "rc /p"
/// writes, with "\n" line ends. Messages go to standard output; does not come
/// back after an error.
std::string preprocessRcScript(StringRef Bytes,
                               const RcPreprocessorOptions &Opts);

/// Step 3, for the text of preprocessRcScript.
RcScript readPreprocessed(StringRef Preprocessed,
                          const RcPreprocessorOptions &Opts);

} // namespace rc
} // namespace llvm

#endif
