//===-- ResourceScriptCppFilter.cpp ----------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===---------------------------------------------------------------------===//
//
// This file implements an interface defined in ResourceScriptCppFilter.h.
//
//===---------------------------------------------------------------------===//

#include "ResourceScriptCppFilter.h"
#include "llvm/ADT/StringExtras.h"

#include <vector>

#ifdef _WIN32
#include "llvm/Support/Windows/WindowsSupport.h"
#endif

using namespace llvm;

namespace {

class Filter {
public:
  explicit Filter(StringRef Input,
                  std::vector<std::pair<size_t, int>> *CodePages,
                  std::vector<SourceLine> *Lines, StringRef File,
                  std::vector<CodePageError> *Errors)
      : Data(Input), DataLength(Input.size()), CodePages(CodePages),
        Lines(Lines), Errors(Errors), CurFile(File.str()) {}

  std::string run();

private:
  // Parse the line, returning whether the line should be included in
  // the output.
  void parseCodePage(StringRef Pragma);
  bool parseLine(StringRef Line);

  bool streamEof() const;

  StringRef Data;
  size_t DataLength;

  size_t Pos = 0;
  bool Outputting = true;
  std::vector<std::pair<size_t, int>> *CodePages;
  size_t OutputSize = 0;
  // openrt RC-MESSAGES: the source position of the next line.
  std::vector<SourceLine> *Lines;
  std::vector<CodePageError> *Errors;
  std::string CurFile;
  unsigned CurLine = 1;
  bool WasMarker = false;
};

std::string Filter::run() {
  std::vector<StringRef> Output;

  while (!streamEof() && Pos != StringRef::npos) {
    size_t LineStart = Pos;
    Pos = Data.find_first_of("\r\n", Pos);
    Pos = Data.find_first_not_of("\r\n", Pos);
    StringRef Line = Data.take_front(Pos).drop_front(LineStart);
    // A lone carriage return is not a line (rc.exe drops it).
    unsigned Breaks = Line.count('\n');

    WasMarker = false;
    if (parseLine(Line)) {
      if (Lines)
        Lines->push_back({OutputSize, CurFile, CurLine});
      Output.push_back(Line);
      OutputSize += Line.size();
    }
    // After a line marker the next line has its number.
    CurLine += WasMarker ? (Breaks ? Breaks - 1 : 0) : Breaks;
  }

  return llvm::join(Output, "");
}

void Filter::parseCodePage(StringRef P) {
  // openrt RC-MESSAGES: the errors as rc.exe has them.
  auto Error = [&](unsigned Code, const Twine &Text, bool Fatal) {
    if (Errors)
      Errors->push_back({CurFile, CurLine, Code, Text.str(), Fatal});
  };
  P = P.ltrim().rtrim("\r\n");
  if (!P.consume_front("("))
    return Error(4210, "Missing left parenthesis in code_page #pragma", false);
  P = P.ltrim();
  int CP = 0;
  if (P.consume_front_insensitive("default"))
    CP = -1;
  else if (P.consumeInteger(10, CP) || CP == 0)
    return Error(4212, "Codepage not integer:  " + P, false);
  else if (CP == 1200)
    return Error(4213, "Codepage 1200 (Unicode) not allowed:  ignored", true);
#ifdef _WIN32
  else if (CP != 65001 && !IsValidCodePage(CP))
    return Error(4214, "Codepage not valid:  ignored", true);
#endif
  CodePages->emplace_back(OutputSize, CP);
  if (!P.ltrim().starts_with(")"))
    Error(4211, "Missing right parenthesis in code_page #pragma", false);
}

bool Filter::parseLine(StringRef Line) {
  Line = Line.ltrim();

  if (!Line.consume_front("#")) {
    // A normal content line, filtered according to the current mode.
    return Outputting;
  }

  // Found a preprocessing directive line. From here on, we always return
  // false since the preprocessing directives should be filtered out.

  // openrt RC-PRAGMA-CODEPAGE: rc.exe reads the text after
  // "#pragma code_page(N)" in code page N (observed: a UTF-8 copyright sign
  // after code_page(65001) is U+00A9); record where it takes effect.
  {
    StringRef P = Line.ltrim();
    if (Outputting && CodePages && P.consume_front("pragma")) {
      P = P.ltrim();
      if (P.consume_front("code_page"))
        parseCodePage(P);
      return false;
    }
  }

  Line.consume_front("line");
  if (!Line.starts_with(" "))
    return false; // Not a line directive (pragma etc).

  // #line 123 "path/file.h"
  // # 123 "path/file.h" 1

  Line =
      Line.ltrim(); // There could be multiple spaces after the #line directive

  size_t N;
  if (Line.consumeInteger(10, N)) // Returns true to signify an error
    return false;

  Line = Line.ltrim();

  if (!Line.consume_front("\""))
    return false; // Malformed line, no quote found.

  // Split the string at the last quote (in case the path name had
  // escaped quotes as well).
  Line = Line.rsplit('"').first;

  // openrt RC-MESSAGES: the file and line of the next line.
  CurLine = N;
  WasMarker = true;
  CurFile.clear();
  for (size_t I = 0; I < Line.size(); ++I) {
    if (Line[I] == '\\' && I + 1 < Line.size())
      ++I;
    CurFile.push_back(Line[I]);
  }

  StringRef Ext = Line.rsplit('.').second;

  if (Ext.equals_insensitive("h") || Ext.equals_insensitive("c")) {
    Outputting = false;
  } else {
    Outputting = true;
  }

  return false;
}

bool Filter::streamEof() const { return Pos == DataLength; }

} // anonymous namespace

namespace llvm {

std::string filterCppOutput(StringRef Input,
                            std::vector<std::pair<size_t, int>> *CodePages,
                            std::vector<SourceLine> *Lines, StringRef File,
                            std::vector<CodePageError> *Errors) {
  return Filter(Input, CodePages, Lines, File, Errors).run();
}

} // namespace llvm
