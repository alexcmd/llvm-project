//===- LibDefCheck.cpp - lib.exe's checks of a .def file ------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "LibDefCheck.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/ADT/StringSet.h"
#include "llvm/ADT/StringSwitch.h"
#include "llvm/Support/ConvertUTF.h"
#include <algorithm>
#include <map>
#include <optional>

using namespace llvm;
using namespace llvm::object;

namespace {
// Text: "=", "==" or a name. Word: the blank-separated word it is part of,
// which is what the messages show.
struct DefToken {
  StringRef Text, Word;
};
} // namespace

static void tokenize(StringRef Line, SmallVectorImpl<DefToken> &Toks) {
  const StringRef Blank = " \t\v\f,";
  while (true) {
    Line = Line.ltrim(Blank);
    if (Line.empty())
      return;
    StringRef Word = Line.substr(0, Line.find_first_of(Blank));
    Line = Line.drop_front(Word.size());
    for (StringRef W = Word; !W.empty();) {
      size_t N = W.starts_with("==")  ? 2
                 : W.starts_with("=") ? 1
                                      : std::min(W.find('='), W.size());
      Toks.push_back({W.substr(0, N), Word});
      W = W.drop_front(N);
    }
  }
}

uint16_t llvm::parseLinkOrdinal(StringRef Text) {
  bool Negative = false;
  if (!Text.consume_front("+"))
    Negative = Text.consume_front("-");
  uint32_t N = 0;
  for (char C : Text) {
    if (!isDigit(C))
      break;
    N = N * 10 + (C - '0');
  }
  if (Negative)
    N = 0 - N;
  return N > 0xFFFF ? 0 : N;
}

// name[=internal][==import] [@n [NONAME]] [DATA|CONSTANT] [PRIVATE]
// [EXPORTAS name]. More than lib.exe takes: blanks around "==", "DATA @n".
static std::string checkExport(ArrayRef<DefToken> T, StringRef Where,
                               LinkDefDiag &Diag) {
  auto Syntax = [&](StringRef Word) {
    Diag.fatal(1118, "syntax error in '" + Word + "' statement", Where);
  };
  size_t I = 0;
  auto IsName = [&] {
    return I < T.size() && T[I].Text != "=" && T[I].Text != "==";
  };
  if (!IsName())
    return ""; // "=a": accepted, no export
  std::string Out = T[I++].Text.str();
  for (StringRef Op : {"=", "=="}) {
    if (I == T.size() || T[I].Text != Op)
      continue;
    ++I;
    if (I == T.size())
      break; // "a =": the export a
    if (!IsName())
      Syntax(T[std::min(I + 1, T.size() - 1)].Word);
    Out += (" " + Op + " " + T[I++].Text).str();
  }
  bool Ordinal = false, Data = false, Last = false;
  while (I < T.size()) {
    StringRef Tok = T[I].Text, Word = T[I].Word;
    ++I;
    if (Tok.equals_insensitive("EXPORTAS")) {
      if (!IsName())
        Syntax(Word);
      Out += (" EXPORTAS " + T[I++].Text).str();
      Last = true;
      if (I < T.size())
        Syntax(T[I].Word);
      break;
    }
    if (Last)
      Syntax(Word);
    if (!Ordinal && Tok.consume_front("@")) {
      Ordinal = true;
      if (Tok.empty() && I < T.size())
        Tok = T[I++].Text;
      uint16_t N = parseLinkOrdinal(Tok);
      if (!N)
        Diag.fatal(1119, "invalid ordinal number '" + Tok + "'", Where);
      Out += " @" + std::to_string(N);
      if (I < T.size() && T[I].Text.equals_insensitive("NONAME")) {
        ++I;
        Out += " NONAME";
      }
    } else if (!Data && Tok.equals_insensitive("DATA")) {
      Data = true;
      Out += " DATA";
    } else if (!Data && Tok.equals_insensitive("CONSTANT")) {
      Data = true;
      Diag.warn(4087, "CONSTANT keyword is obsolete; use DATA", Where);
      Out += " CONSTANT";
    } else if (Tok.equals_insensitive("PRIVATE")) {
      Out += " PRIVATE";
      Last = true;
    } else {
      Syntax(Word);
    }
  }
  return Out;
}

// The /SECTION letters, in alphabetical order as link.exe writes them into the
// .exp, of the words after a name in SECTIONS; none if a word is no attribute.
static std::optional<std::string> sectionLetters(StringRef Words) {
  std::string Letters;
  SmallVector<StringRef, 4> Parts;
  Words.split(Parts, ' ', -1, /*KeepEmpty=*/false);
  for (StringRef W : Parts) {
    StringRef L = StringSwitch<StringRef>(W)
                      .CaseLower("READ", "R")
                      .CaseLower("WRITE", "W")
                      .CaseLower("EXECUTE", "E")
                      .CaseLower("SHARED", "S")
                      .CaseLower("DISCARDABLE", "D")
                      .CaseLower("READWRITE", "RW")
                      .CaseLower("EXECUTEREAD", "ER")
                      .Default("");
    if (L.empty())
      return std::nullopt;
    Letters += L;
  }
  llvm::sort(Letters);
  Letters.erase(llvm::unique(Letters), Letters.end());
  return Letters;
}

std::string llvm::checkLinkDefFile(
    StringRef Text, StringRef Path, LinkDefDiag &Diag,
    std::vector<std::pair<std::string, std::string>> &Sections) {
  // link.exe reads UTF-8 and UTF-16 files that start with a byte order mark.
  std::string Converted;
  if (hasUTF16ByteOrderMark(ArrayRef(Text.data(), Text.size())) &&
      convertUTF16ToUTF8String(ArrayRef(Text.data(), Text.size()), Converted))
    Text = Converted;
  Text.consume_front("\xEF\xBB\xBF");

  enum { InTop, InExports, InSections } State = InTop;
  std::string Out;
  unsigned LineNo = 0;
  while (!Text.empty()) {
    StringRef Line;
    std::tie(Line, Text) = Text.split('\n');
    ++LineNo;
    // The parser stops at a NUL as well.
    Line = Line.substr(0, Line.find(';')).trim();
    if (Line.empty()) {
      Out += "\n";
      continue;
    }
    const std::string Where = (Path + "(" + Twine(LineNo) + ")").str();
    auto Syntax = [&](StringRef Word) {
      Diag.fatal(1118, "syntax error in '" + Word + "' statement", Where);
    };
    StringRef Word = Line.substr(0, Line.find_first_of(" \t\v\f"));
    SmallVector<DefToken, 8> T;
    tokenize(Line, T);
    ArrayRef<DefToken> Args = ArrayRef(T).drop_front(T.empty() ? 0 : 1);

    auto Section = [&](StringRef S) {
      auto [Name, Words] = S.split(' ');
      std::optional<std::string> Letters = sectionLetters(Words);
      if (!Letters)
        Syntax("SECTIONS");
      if (!Letters->empty())
        Sections.emplace_back(Name.str(), *Letters);
    };

    if (Word == "EXPORTS") {
      State = InExports;
      Out += "EXPORTS";
      if (!Args.empty())
        Out += " " + checkExport(Args, Where, Diag);
    } else if (Word == "LIBRARY" || Word == "NAME") {
      State = InTop;
      // A quoted name is left to the parser.
      if (!Line.contains('"')) {
        size_t Base = 0;
        while (Base < Args.size() && Args[Base].Text != "BASE")
          ++Base;
        if (Base > 1)
          Syntax(Word);
        // "LIBRARY x BASE=" is accepted; the parser wants no BASE then.
        if (Args.size() == Base + 2 && Args[Base + 1].Text == "=") {
          Line = Line.substr(0, Line.rfind("BASE"));
        } else if (Base < Args.size()) {
          uint64_t N;
          if (Args.size() < Base + 3 || Args[Base + 1].Text != "=" ||
              Args[Base + 2].Text.getAsInteger(0, N))
            Syntax("NAME");
          if (Args.size() > Base + 3)
            Syntax(Word);
        }
      }
      std::string S = Line.str();
      if (!Line.contains('"'))
        std::replace(S.begin(), S.end(), ',', ' ');
      Out += S;
    } else if (Word == "VERSION") {
      State = InTop;
      unsigned N;
      if (Args.size() != 1)
        Syntax(Word);
      auto [Major, Minor] = Args[0].Text.split('.');
      if (Major.getAsInteger(10, N) || N > 0xFFFF ||
          (!Minor.empty() && (Minor.getAsInteger(10, N) || N > 0xFFFF)))
        Syntax(Word);
      Out += Line;
    } else if (Word == "HEAPSIZE" || Word == "STACKSIZE") {
      State = InTop;
      uint64_t Reserve, Commit = 0;
      if (Args.empty() || Args[0].Text.getAsInteger(0, Reserve) ||
          (Args.size() > 1 && Args[1].Text.getAsInteger(0, Commit)))
        Syntax(Word);
      if (Commit > Reserve)
        Diag.fatal(1229,
                   "Commit size greater than reserve size in '" + Word + "'",
                   Where);
      if (Args.size() > 2)
        Syntax(Word);
      Out += Line;
    } else if (Word == "SECTIONS") {
      State = InSections;
      std::string Rest = Line.drop_front(Word.size()).trim().str();
      std::replace(Rest.begin(), Rest.end(), '\t', ' ');
      if (!Rest.empty())
        Section(Rest);
    } else if (State == InSections) {
      std::string Rest = Line.str();
      std::replace(Rest.begin(), Rest.end(), '\t', ' ');
      Section(Rest);
    } else if (State == InExports) {
      Out += checkExport(T, Where, Diag);
    } else {
      Diag.warn(4017,
                Word + " statement not supported for the target platform; "
                       "ignored",
                Where);
    }
    Out += "\n";
  }
  return Out;
}

static StringRef entryName(const COFFShortExport &E) {
  return E.ExtName.empty() ? StringRef(E.Name) : StringRef(E.ExtName);
}

void llvm::warnRepeatedExports(ArrayRef<COFFShortExport> Exports,
                               StringRef Path, LibDiag &Diag) {
  StringMap<uint16_t> Seen;
  for (const COFFShortExport &E : Exports) {
    auto [It, New] = Seen.try_emplace(entryName(E), E.Ordinal);
    if (!New && It->second != E.Ordinal)
      Diag.warn(4197,
                "export '" + entryName(E) +
                    "' specified multiple times; using first specification",
                Path);
  }
}

void llvm::checkDuplicateOrdinals(ArrayRef<COFFShortExport> Exports,
                                  StringRef Path, LibDiag &Diag) {
  StringSet<> Seen;
  std::map<uint16_t, StringRef> Users;
  for (const COFFShortExport &E : Exports)
    if (Seen.insert(entryName(E)).second && E.Ordinal &&
        !Users.emplace(E.Ordinal, entryName(E)).second)
      Diag.fatal(1121, "duplicate ordinal number '" + Twine(E.Ordinal) + "'",
                 Path);
}
