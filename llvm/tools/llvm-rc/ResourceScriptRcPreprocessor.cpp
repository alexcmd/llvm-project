//===-- ResourceScriptRcPreprocessor.cpp ------------------------*- C++-*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===---------------------------------------------------------------------===//
//
// openrt RC-PREPROCESSOR: see the header.
//
//===---------------------------------------------------------------------===//

#include "ResourceScriptRcPreprocessor.h"
#include "CodePageSupport.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/ADT/StringSet.h"
#include "llvm/ADT/StringSwitch.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/raw_ostream.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <optional>

namespace llvm {
namespace rc {

namespace {

// The character that marks an identifier that is not expanded again, in text
// that is read again (rc.exe seems to use it for the same: in a script it and
// the character after it disappear).
constexpr char Painted = '\x04';
// rc.exe gives up here.
constexpr unsigned MaxIncludeDepth = 500;
// The end of macros in arguments of macros, and of their text.
constexpr size_t MaxSources = 1000, MaxOutput = size_t(1) << 27;
// The longest line of a script, and the longest identifier (with the line break
// and the end of the text in its buffer).
constexpr size_t MaxLineLength = 8272;
constexpr size_t MaxIdentifier = 4095;

// Characters from U+0100 on are part of identifiers (so the macro "A" is not
// expanded in "A\u2019"), the ones from U+0080 to U+00FF are not.
bool isIdentStart(char C) {
  return isAlpha(C) || C == '_' || C == '$' || uint8_t(C) >= 0xC4;
}
// The bytes of the identifier in front.
size_t identLength(StringRef S) {
  size_t I = 0;
  while (I < S.size()) {
    if (!isIdentStart(S[I]) && !isDigit(S[I]))
      break;
    if (uint8_t(S[I++]) < 0x80)
      continue;
    while (I < S.size() && (S[I] & 0xC0) == 0x80)
      ++I;
  }
  return I;
}
bool isWhite(char C) { return C == ' ' || C == '\t' || C == '\v' || C == '\f'; }

// The directory of a file with the separator after it.
StringRef dirOf(StringRef File) {
  size_t Sep = File.find_last_of("\\/:");
  return Sep == StringRef::npos ? StringRef() : File.take_front(Sep + 1);
}

// What is after "# " in a line marker of a C preprocessor: 5 "file" 1 3
bool isLineMarker(StringRef S) {
  StringRef Digits = S.take_while(isDigit);
  S = S.drop_front(Digits.size());
  if (Digits.empty() || !S.consume_front(" \""))
    return false;
  StringRef Flags = S.drop_front(
      S.rfind('"') == StringRef::npos ? S.size() : S.rfind('"') + 1);
  return S.contains('"') && !S.take_front(S.rfind('"')).contains('"') &&
         Flags.find_first_not_of(" 1234\r") == StringRef::npos;
}

// Drops the white space in front that rc.exe drops.
StringRef trimFront(StringRef S) {
  static const StringLiteral Spaces[] = {" ",
                                         "\t",
                                         "\v",
                                         "\f",
                                         "\r",
                                         "\xC2\xA0",
                                         "\xE1\x9A\x80",
                                         "\xE1\xA0\x8E",
                                         "\xE2\x80\xA8",
                                         "\xE2\x80\xA9",
                                         "\xE2\x80\xAF",
                                         "\xE2\x81\x9F",
                                         "\xE3\x80\x80",
                                         "\xEF\xBB\xBF"};
  while (true) {
    size_t Size = S.size();
    for (StringRef Space : Spaces)
      S.consume_front(Space);
    // U+2000 to U+200A.
    if (S.starts_with("\xE2\x80") && S.size() > 2 && uint8_t(S[2]) >= 0x80 &&
        uint8_t(S[2]) <= 0x8A)
      S = S.drop_front(3);
    if (S.size() == Size)
      return S;
  }
}

// Messages of the preprocessor: "file(line) : error RC<code>: text".
class Messages {
public:
  explicit Messages(const RcPreprocessorOptions &Opts) : Opts(Opts) {}

  void error(StringRef At, unsigned Code, const Twine &Text) {
    outs() << At << "error RC" << Code << ": " << Text << "\n";
    ++Errors;
  }
  void warning(StringRef At, unsigned Code, const Twine &Text) {
    outs() << At << "warning RC" << Code << ": " << Text << "\n";
  }
  [[noreturn]] void fatal(StringRef At, unsigned Code, const Twine &Text) {
    outs() << At << "fatal error RC" << Code << ": " << Text << "\n";
    end(Errors + 1);
  }
  void endIfErrors() {
    if (!Errors)
      return;
    outs() << "fatal error RC1116: RC terminating after preprocessor errors\n";
    end(Errors + 1);
  }

private:
  [[noreturn]] void end(unsigned Code) {
    outs().flush();
    Opts.Exit(int(std::min(Code, 255U)));
    llvm_unreachable("the exit came back");
  }

  const RcPreprocessorOptions &Opts;
  unsigned Errors = 0;
};

//===-- "#pragma code_page" -----------------------------------------------===//

struct PragmaResult {
  unsigned Error = 0; // Its number.
  std::string Text;
  int CodePage = 0;
  bool isFatal() const { return Error == 4213 || Error == 4214; }
};

// What is after "code_page" in the pragma. The preprocessor reads the number as
// one of C.
PragmaResult parseCodePage(StringRef P, int Default, bool IsC = false) {
  PragmaResult R;
  auto Error = [&](unsigned Code, const Twine &Text) {
    R.Error = Code;
    R.Text = Text.str();
    return R;
  };
  P = P.rtrim("\r\n").ltrim(" \t\v\f");
  if (!P.consume_front("("))
    return Error(4210, "Missing left parenthesis in code_page #pragma");
  P = P.ltrim(" \t\v\f");
  if (P.consume_front_insensitive("default")) {
    R.CodePage = Default;
  } else {
    unsigned Radix = 10;
    if (IsC && P.consume_front_insensitive("0x"))
      Radix = 16;
    else if (IsC && P.starts_with("0"))
      Radix = 8;
    uint32_t V = 0;
    uint64_t Full = 0;
    while (!P.empty() && hexDigitValue(P[0]) < Radix) {
      Full = std::min<uint64_t>(Full * Radix + hexDigitValue(P[0]), ~0U);
      V = V * Radix + hexDigitValue(P[0]);
      P = P.drop_front();
    }
    if (!V || (IsC && Full > 0x7FFFFFFF))
      return Error(4212, "Codepage not integer:  " + P);
    if (IsC)
      P = P.drop_while([](char C) { return StringRef("uUlL").contains(C); });
    if (!P.ltrim(" \t\v\f").starts_with(")") && !IsC)
      return Error(4211, "Missing right parenthesis in code_page #pragma");
    if (V == 1200)
      return Error(4213, "Codepage 1200 (Unicode) not allowed:  ignored");
    if (!isValidCodePage(V))
      return Error(4214, "Codepage not valid:  ignored");
    R.CodePage = int(V);
  }
  if (!P.ltrim(" \t\v\f").starts_with(")"))
    return Error(4211, "Missing right parenthesis in code_page #pragma");
  return R;
}

//===-- Step 1: reading the script ----------------------------------------===//

class ScriptReader {
public:
  ScriptReader(const RcPreprocessorOptions &Opts, Messages &Msg)
      : Opts(Opts), Msg(Msg) {}

  // With KeepLines the empty lines become "#line +N" (that many lines were
  // dropped), else "#line" with the number of the next line, which is what
  // rc.exe does (and which makes an empty line end the numbers of a "#line"
  // in the script).
  std::string run(StringRef Bytes, bool KeepLines);

private:
  const RcPreprocessorOptions &Opts;
  Messages &Msg;
};

std::string ScriptReader::run(StringRef Bytes, bool KeepLines) {
  int CodePage = Opts.CodePage;
  std::string Utf16;
  bool IsUtf16 = isUtf16Text(Bytes), HasMark = Bytes.starts_with("\xff\xfe");
  if (IsUtf16) {
    Utf16 = utf16BytesToUtf8(Bytes);
    Bytes = Utf16;
  } else if (Bytes.consume_front("\xEF\xBB\xBF")) {
    CodePage = 65001;
  }

  std::string Out, Expanded, Text;
  unsigned LineNo = 0, Dropped = 0;
  // Whether a "#line" is due.
  bool NeedLine = !KeepLines;
  auto At = [&]() {
    // The line before, none for the first one.
    return LineNo > 1 ? (Opts.File + "(" + Twine(LineNo - 1) + ") : ").str()
                      : std::string();
  };
  // A line (its bytes) may go on in another one.
  std::string Raw;
  bool MoreOfLine = false;
  while (!Bytes.empty() || MoreOfLine) {
    ++LineNo;
    if (!MoreOfLine) {
      auto [Line, Rest] = Bytes.split('\n');
      Bytes = Rest;
      // Carriage returns are dropped; a null character ends the line.
      Raw.clear();
      for (char C : Line.take_until([](char C) { return C == 0; }))
        if (C != '\r')
          Raw.push_back(C);
    }
    // A tab goes to the next multiple of 8; a byte (a unit of UTF-16, also
    // of the mark) is a column.
    size_t Col = IsUtf16 && LineNo == 1 && HasMark, I = 0;
    Expanded.clear();
    for (; I < Raw.size() && Col < MaxLineLength; ++I) {
      char C = Raw[I];
      if (C == '\t') {
        unsigned N = 8 - Col % 8;
        Expanded.append(N, ' ');
        Col += N;
        continue;
      }
      Expanded.push_back(C);
      if (!IsUtf16) {
        ++Col;
        continue;
      }
      Col += uint8_t(C) >= 0xF0 ? 2 : 1;
      while (I + 1 < Raw.size() && (Raw[I + 1] & 0xC0) == 0x80)
        Expanded.push_back(Raw[++I]);
    }
    // The rest is another line for rc.exe (with the line break alone, too).
    MoreOfLine = Col >= MaxLineLength;
    Raw.erase(0, I);
    Text.clear();
    if (IsUtf16)
      Text = Expanded;
    else if (!decodeToUtf8(CodePage, Expanded, Text))
      Msg.fatal(At(), 22105, "MultiByteToWideChar failed.");

    StringRef S = trimFront(Text);
    if (S.empty()) {
      NeedLine = true;
      ++Dropped;
      continue;
    }
    StringRef P = S;
    if (P.consume_front_insensitive("#pragma")) {
      P = P.ltrim(" \t\v\f");
      // Other pragmas are dropped, without a "#line".
      if (!P.consume_front_insensitive("code_page")) {
        ++Dropped;
        continue;
      }
      PragmaResult R = parseCodePage(P, Opts.CodePage);
      if (R.isFatal())
        Msg.fatal(At(), R.Error, R.Text);
      if (R.Error) {
        Msg.error(At(), R.Error, R.Text);
        ++Dropped;
        continue;
      }
      if (!IsUtf16) {
        CodePage = R.CodePage;
        std::string Empty;
        if (!decodeToUtf8(CodePage, "", Empty))
          Msg.fatal(At(), 22105, "MultiByteToWideChar failed.");
      }
      if (KeepLines && Dropped)
        Out += ("#line +" + Twine(Dropped) + "\n").str();
      Dropped = 0;
      Out += S;
      Out += '\n';
      continue;
    }
    if (KeepLines && Dropped)
      Out += ("#line +" + Twine(Dropped) + "\n").str();
    Dropped = 0;
    if (!KeepLines && NeedLine)
      Out += ("#line " + Twine(LineNo) + "\n").str();
    NeedLine = false;
    Out += S;
    Out += '\n';
  }
  return Out;
}

//===-- Step 2: directives and macros -------------------------------------===//

struct MacroPiece {
  // Text, an argument (expanded, or as it is next to "##"), "#" and "#@".
  enum KindTy { Text, Arg, RawArg, String, Char } Kind;
  std::string Str;
  unsigned Index = 0;

  bool operator==(const MacroPiece &O) const {
    return Kind == O.Kind && Str == O.Str && Index == O.Index;
  }
};

struct Macro {
  bool IsFunction = false;
  unsigned NumParams = 0;
  std::vector<MacroPiece> Body;
  // Being expanded, so it is not expanded again.
  unsigned Active = 0;

  bool operator==(const Macro &O) const {
    return IsFunction == O.IsFunction && NumParams == O.NumParams &&
           Body == O.Body;
  }
};

class Preprocessor {
public:
  Preprocessor(const RcPreprocessorOptions &Opts, Messages &Msg)
      : Opts(Opts), Msg(Msg), CodePage(Opts.CodePage) {}

  std::string run(std::string Script);

private:
  // A source of characters: a file or (Parent is set or not) the expansion of
  // a macro, or text of its own (the end of it is the end of the input).
  struct Source {
    std::string Text;
    size_t Pos = 0;
    std::shared_ptr<Macro> Expanding;
    bool IsFile = false, IsMain = false, IsAlone = false;
    // Of a file.
    std::string Name, Dir;
    unsigned Line = 1;
    bool atEnd() const { return Pos >= Text.size(); }
    char peek(size_t N = 0) const {
      return Pos + N < Text.size() ? Text[Pos + N] : 0;
    }
  };

  struct Condition {
    bool Taken;
  };

  // Messages.
  std::string at();
  void error(unsigned Code, const Twine &Text) { Msg.error(at(), Code, Text); }
  void warning(unsigned Code, const Twine &Text) {
    Msg.warning(at(), Code, Text);
  }
  [[noreturn]] void fatal(unsigned Code, const Twine &Text) {
    Msg.fatal(at(), Code, Text);
  }
  [[noreturn]] void unexpectedEnd() {
    fatal(1004, "unexpected end of file found");
  }

  Source &top() { return *Sources.back(); }
  Source &file();
  void pop();
  // Whether the rest of the source has only the end of the file: rc.exe fails
  // when a token ends there.
  void checkCutOff(Source &S) {
    if (S.IsFile && S.atEnd())
      unexpectedEnd();
  }
  void newline(Source &S, std::string &Out) {
    ++S.Line;
    Out += '\n';
  }
  // Drops line splices; the line breaks go to Out.
  void skipSplices(Source &S, std::string &Out) {
    while (S.IsFile && S.peek() == '\\' && S.peek(1) == '\n') {
      S.Pos += 2;
      newline(S, Out);
    }
  }
  // Drops white space, comments and splices, but no line break.
  void skipWhite(Source &S, std::string &Out) {
    while (true) {
      skipSplices(S, Out);
      if (isWhite(S.peek()))
        ++S.Pos;
      else if (!skipComment(S, Out))
        return;
    }
  }
  // Drops a comment, if there is one here; its line breaks go to Out.
  bool skipComment(Source &S, std::string &Out);

  // Reads the input up to the end of a source that is alone (Out gets text
  // that is read again) or of the script.
  void scan(std::string &Out, bool IsFinal);
  void scanIdentifier(std::string &Out, bool IsFinal);
  void scanNumber(std::string &Out, bool Check);
  void scanString(std::string &Out);
  std::string readIdentifier(Source &S, std::string &Breaks);

  // Macros.
  bool findOpenParen(bool &SawSpace, std::string &Breaks);
  std::vector<std::string> readArguments(StringRef Name, const Macro &M,
                                         std::string &Breaks);
  std::string expandAlone(StringRef Text, bool InIf = false);
  std::string substitute(const Macro &M, ArrayRef<std::string> Args);
  void define(StringRef Text);
  void addMacro(StringRef Name, Macro M);
  void unknownCharacter(StringRef C);
  void parseBody(StringRef Text, ArrayRef<std::string> Params, Macro &M);

  // Directives.
  void directive(std::string &Out);
  std::string readDirectiveLine(Source &S, std::string &Breaks,
                                bool IsIf = false);
  void readExtra(Source &S, std::string &Breaks, StringRef Directive);
  std::string readRawLine(Source &S, std::string &Breaks);
  void include(std::string &Out, std::string Breaks);
  bool tryInclude(StringRef Path);
  void lineDirective(StringRef Text, std::string &Out, StringRef Breaks);
  void pragma(StringRef Text, std::string &Out, StringRef Breaks);
  void emitLine(std::string &Out);
  enum InactiveKind { AfterFalseIf, AfterFalseIfdef, AfterActive, AfterElse };
  void skipInactive(std::string &Out, InactiveKind Kind);
  bool evaluate(StringRef Text);
  bool isDefined(StringRef Name) const { return Macros.count(Name); }
  const RcPreprocessorOptions &Opts;
  Messages &Msg;
  int CodePage;
  std::vector<std::unique_ptr<Source>> Sources;
  StringMap<std::shared_ptr<Macro>> Macros;
  std::vector<Condition> Conditions;
  bool InIf = false;
  bool LineStart = true;
};

std::string Preprocessor::at() {
  for (auto &S : llvm::reverse(Sources))
    if (S->IsFile)
      return (S->Name + "(" + Twine(S->Line) + ") : ").str();
  return std::string();
}

Preprocessor::Source &Preprocessor::file() {
  for (auto &S : llvm::reverse(Sources))
    if (S->IsFile)
      return *S;
  llvm_unreachable("no file");
}

void Preprocessor::pop() {
  if (top().Expanding)
    --top().Expanding->Active;
  Sources.pop_back();
}

bool Preprocessor::skipComment(Source &S, std::string &Out) {
  if (!S.IsFile || S.peek() != '/')
    return false;
  size_t Start = S.Pos;
  unsigned StartLine = S.Line;
  size_t OutSize = Out.size();
  ++S.Pos;
  skipSplices(S, Out);
  char C = S.peek();
  if (C != '/' && C != '*') {
    checkCutOff(S);
    S.Pos = Start;
    S.Line = StartLine;
    Out.resize(OutSize);
    return false;
  }
  ++S.Pos;
  if (C == '/') {
    while (true) {
      skipSplices(S, Out);
      checkCutOff(S);
      if (S.peek() == '\n')
        return true;
      ++S.Pos;
    }
  }
  while (true) {
    skipSplices(S, Out);
    checkCutOff(S);
    char Ch = S.peek();
    ++S.Pos;
    if (Ch == '\n') {
      newline(S, Out);
    } else if (Ch == '*') {
      skipSplices(S, Out);
      if (S.peek() == '/') {
        ++S.Pos;
        return true;
      }
    }
  }
}

std::string Preprocessor::readIdentifier(Source &S, std::string &Breaks) {
  std::string Name;
  while (true) {
    skipSplices(S, Breaks);
    if (S.atEnd())
      break;
    size_t Length = identLength(StringRef(S.Text).substr(S.Pos));
    if (!Length)
      break;
    Name += StringRef(S.Text).substr(S.Pos, Length);
    S.Pos += Length;
  }
  checkCutOff(S);
  if (Name.size() > MaxIdentifier)
    fatal(1067, "compiler limit : identifier overflowed internal buffer");
  return Name;
}

// A string or character constant. It ends with the line.
void Preprocessor::scanString(std::string &Out) {
  Source &S = top();
  char Quote = S.peek();
  std::string Text(1, Quote);
  ++S.Pos;
  while (true) {
    checkCutOff(S);
    if (S.atEnd() || S.peek() == '\n')
      break;
    char C = S.peek();
    if (C == '\x1a' && S.IsFile)
      unexpectedEnd();
    ++S.Pos;
    Text.push_back(C);
    if (C == Quote)
      break;
    if (C == '\\') {
      if (S.IsFile && S.peek() == '\n') {
        // The splice is kept in the string.
        // (Not counted as a line.)
        ++S.Pos;
        Text.push_back(SpliceBreak);
        continue;
      }
      skipSplices(S, Out);
      checkCutOff(S);
      if (S.atEnd() || S.peek() == '\n')
        break;
      Text.push_back(S.peek());
      ++S.Pos;
    }
  }
  Out += Text;
}

// (A float with an exponent is an error; only the text that is written is
// checked.)
void Preprocessor::scanNumber(std::string &Out, bool Check) {
  Source &S = top();
  std::string Text;
  auto Next = [&]() {
    skipSplices(S, Out);
    checkCutOff(S);
    return S.peek();
  };
  auto Take = [&]() {
    Text.push_back(S.peek());
    ++S.Pos;
  };
  char First = S.peek();
  Take();
  char C = Next();
  if (First == '0' && (C == 'x' || C == 'X')) {
    Take();
    while (isHexDigit(Next()))
      Take();
  } else {
    while (isDigit(Next()))
      Take();
    if (Next() == '.') {
      Take();
      while (isDigit(Next()))
        Take();
    }
    C = Next();
    if (C == 'e' || C == 'E') {
      Take();
      if (Next() == '+' || Next() == '-')
        Take();
      if (Check && isDigit(Next()))
        error(2021, "expected exponent value, not '" + Twine(S.peek()) + "'");
      while (isDigit(Next()))
        Take();
    }
  }
  // One "U" and one "L".
  bool HasU = false, HasL = false;
  while (true) {
    C = toLower(Next());
    if ((C != 'u' || HasU) && (C != 'l' || HasL))
      break;
    (C == 'u' ? HasU : HasL) = true;
    Take();
  }
  Out += Text;
}

void Preprocessor::scanIdentifier(std::string &Out, bool IsFinal) {
  bool IsPainted = top().peek() == Painted;
  if (IsPainted)
    ++top().Pos;
  std::string Name = readIdentifier(top(), Out);
  if (InIf && Name == "defined") {
    Source &S = top();
    auto SkipWhite = [&]() {
      while (isWhite(S.peek()))
        ++S.Pos;
    };
    SkipWhite();
    bool HasParen = S.peek() == '(';
    if (HasParen) {
      ++S.Pos;
      SkipWhite();
    }
    if (S.peek() == Painted)
      ++S.Pos;
    std::string Id;
    if (isIdentStart(S.peek()))
      Id = readIdentifier(S, Out);
    else if (HasParen)
      error(2004, "expected 'defined(id)'");
    if (HasParen) {
      SkipWhite();
      if (S.peek() == ')')
        ++S.Pos;
      else
        warning(4004, "missing close parenthesis after 'defined'");
    }
    Out += isDefined(Id) ? "1 " : "0 ";
    return;
  }
  auto It = Macros.find(Name);
  if (IsPainted || It == Macros.end() || It->second->Active) {
    if (!IsFinal && (IsPainted || It != Macros.end()))
      Out += Painted;
    Out += Name;
    return;
  }
  std::shared_ptr<Macro> M = It->second;
  std::vector<std::string> Args;
  if (M->IsFunction) {
    bool SawSpace = false;
    // (The line breaks of splices and comments come before it.)
    if (!findOpenParen(SawSpace, Out)) {
      Out += Name;
      if (SawSpace)
        Out += ' ';
      return;
    }
    Args = readArguments(Name, *M, Out);
  }
  auto S = std::make_unique<Source>();
  S->Text = substitute(*M, Args);
  S->Expanding = M;
  ++M->Active;
  Sources.push_back(std::move(S));
}

// Goes to the "(" after the name of a macro.
bool Preprocessor::findOpenParen(bool &SawSpace, std::string &Breaks) {
  while (true) {
    Source &S = top();
    if (S.atEnd()) {
      if (S.IsFile)
        unexpectedEnd();
      if (S.IsAlone)
        return false;
      pop();
      continue;
    }
    char C = S.peek();
    if (isWhite(C) || C == '\n') {
      SawSpace = true;
      S.Line += C == '\n';
      ++S.Pos;
      continue;
    }
    if (S.IsFile && C == '\\' && S.peek(1) == '\n') {
      skipSplices(S, Breaks);
      continue;
    }
    if (skipComment(S, Breaks))
      continue;
    if (C != '(')
      return false;
    ++S.Pos;
    return true;
  }
}

std::vector<std::string> Preprocessor::readArguments(StringRef Name,
                                                     const Macro &M,
                                                     std::string &Breaks) {
  std::vector<std::string> Args;
  std::string Arg;
  unsigned Depth = 0;
  bool Space = false;
  auto Add = [&](StringRef Text) {
    if (Space && !Arg.empty())
      Arg += ' ';
    Space = false;
    Arg += Text;
  };
  // An empty argument is none (the ones after it come forward).
  auto Finish = [&]() {
    if (!Arg.empty())
      Args.push_back(std::move(Arg));
    Arg.clear();
    Space = false;
  };
  while (true) {
    Source &S = top();
    if (S.atEnd()) {
      if (S.IsFile || S.IsAlone)
        unexpectedEnd();
      pop();
      continue;
    }
    char C = S.peek();
    if (isWhite(C) || C == '\n') {
      Space = true;
      S.Line += C == '\n';
      ++S.Pos;
      continue;
    }
    if (S.IsFile && C == '\\' && S.peek(1) == '\n') {
      skipSplices(S, Breaks);
      continue;
    }
    if (skipComment(S, Breaks)) {
      Space = true;
      continue;
    }
    if (C == Painted || isIdentStart(C)) {
      bool IsPainted = C == Painted;
      if (IsPainted)
        ++S.Pos;
      std::string Id = readIdentifier(S, Breaks);
      auto It = Macros.find(Id);
      if (IsPainted || (It != Macros.end() && It->second->Active))
        Id.insert(0, 1, Painted);
      Add(Id);
      continue;
    }
    if (isDigit(C)) {
      std::string Number;
      scanNumber(Number, /*Check=*/false);
      Add(Number);
      continue;
    }
    if (C == '"' || C == '\'') {
      std::string Text(1, C);
      ++S.Pos;
      while (true) {
        skipSplices(S, Breaks);
        checkCutOff(S);
        if (S.atEnd() || S.peek() == '\n') {
          if (S.IsFile)
            error(2001, "newline in constant");
          Text.push_back(C);
          break;
        }
        char Ch = S.peek();
        ++S.Pos;
        Text.push_back(Ch);
        if (Ch == C)
          break;
        if (Ch == '\\') {
          skipSplices(S, Breaks);
          if (!S.atEnd() && S.peek() != '\n') {
            Text.push_back(S.peek());
            ++S.Pos;
          }
        }
      }
      Add(Text);
      continue;
    }
    ++S.Pos;
    if (C == '\\') {
      // The character after it is not looked at.
      std::string Text(1, C);
      if (!S.atEnd() && S.peek() != '\n') {
        Text.push_back(S.peek());
        ++S.Pos;
      }
      Add(Text);
      continue;
    }
    if (C == '(') {
      ++Depth;
    } else if (C == ')') {
      if (!Depth)
        break;
      --Depth;
    } else if (C == ',' && !Depth) {
      Finish();
      continue;
    }
    Add(StringRef(&C, 1));
  }
  Finish();
  if (Args.size() > M.NumParams)
    warning(4002, "too many actual parameters for macro '" + Name + "'");
  else if (Args.size() < M.NumParams)
    warning(4003, "not enough actual parameters for macro '" + Name + "'");
  Args.resize(M.NumParams);
  return Args;
}

// Expands the macros in a text of its own.
std::string Preprocessor::expandAlone(StringRef Text, bool IsIf) {
  auto S = std::make_unique<Source>();
  S->Text = Text.str();
  S->IsAlone = true;
  Source *Alone = S.get();
  if (Sources.size() > MaxSources)
    fatal(1009, "compiler limit : macros nested too deeply");
  Sources.push_back(std::move(S));
  bool OldInIf = InIf;
  InIf = IsIf;
  std::string Out;
  scan(Out, /*IsFinal=*/false);
  InIf = OldInIf;
  assert(&top() == Alone);
  (void)Alone;
  Sources.pop_back();
  return Out;
}

static std::string withoutPaint(StringRef Text) {
  std::string Out;
  for (char C : Text)
    if (C != Painted)
      Out.push_back(C);
  return Out;
}

static std::string stringize(StringRef Text) {
  std::string Out = "\"";
  char Quote = 0;
  for (size_t I = 0; I < Text.size(); ++I) {
    char C = Text[I];
    if (Quote && C == '\\') {
      Out += "\\\\";
      if (I + 1 < Text.size()) {
        char Next = Text[++I];
        if (Next == '"' || Next == '\\')
          Out += '\\';
        Out += Next;
      }
      continue;
    }
    if (!Quote && (C == '"' || C == '\''))
      Quote = C;
    else if (C == Quote)
      Quote = 0;
    if (C == '"')
      Out += '\\';
    Out += C;
  }
  return Out + "\"";
}

std::string Preprocessor::substitute(const Macro &M,
                                     ArrayRef<std::string> Args) {
  std::string Out;
  std::vector<std::optional<std::string>> Expanded(Args.size());
  for (const MacroPiece &P : M.Body) {
    // (The body may be of an older definition, see addMacro.)
    if (P.Kind != MacroPiece::Text && P.Index >= Args.size())
      continue;
    switch (P.Kind) {
    case MacroPiece::Text:
      Out += P.Str;
      break;
    case MacroPiece::Arg:
      if (!Expanded[P.Index])
        Expanded[P.Index] = expandAlone(Args[P.Index]);
      Out += *Expanded[P.Index];
      break;
    case MacroPiece::RawArg:
      Out += Args[P.Index];
      break;
    case MacroPiece::String:
      if (!Args[P.Index].empty())
        Out += stringize(withoutPaint(Args[P.Index]));
      break;
    case MacroPiece::Char:
      if (!Args[P.Index].empty())
        Out += "'" + withoutPaint(Args[P.Index]) + "'";
      break;
    }
  }
  return Out;
}

// The body of a macro; its white space is single already, comments are gone.
void Preprocessor::parseBody(StringRef Text, ArrayRef<std::string> Params,
                             Macro &M) {
  Text = Text.trim(" \t\v\f");
  auto AddText = [&](StringRef S) {
    if (M.Body.empty() || M.Body.back().Kind != MacroPiece::Text)
      M.Body.push_back({MacroPiece::Text, "", 0});
    M.Body.back().Str += S;
  };
  bool AfterPaste = false;
  size_t I = 0, N = Text.size();
  auto SkipWhite = [&](size_t J) {
    while (J < N && isWhite(Text[J]))
      ++J;
    return J;
  };
  auto IsPaste = [&](size_t J) { return Text.substr(J).starts_with("##"); };
  while (I < N) {
    char C = Text[I];
    if (isWhite(C)) {
      I = SkipWhite(I);
      if (!IsPaste(I))
        AddText(" ");
      continue;
    }
    if (IsPaste(I)) {
      if (M.Body.empty()) {
        error(2160, "## cannot occur at the beginning of a macro definition");
        error(2162, "expected macro formal parameter");
      }
      I = SkipWhite(I + 2);
      if (I >= N)
        error(2161, "## cannot occur at the end of a macro definition");
      AfterPaste = true;
      continue;
    }
    bool IsOperand = AfterPaste;
    AfterPaste = false;
    if (C == '#') {
      size_t J = I + 1;
      bool IsChar = J < N && Text[J] == '@';
      J = SkipWhite(J + IsChar);
      size_t End = J + identLength(Text.substr(J));
      auto It = llvm::find(Params, Text.slice(J, End));
      if (It == Params.end()) {
        error(2162, "expected macro formal parameter");
        I = J;
        continue;
      }
      M.Body.push_back({IsChar ? MacroPiece::Char : MacroPiece::String, "",
                        unsigned(It - Params.begin())});
      I = End;
      continue;
    }
    if (isIdentStart(C)) {
      size_t End = I + identLength(Text.substr(I));
      StringRef Name = Text.slice(I, End);
      I = End;
      auto It = llvm::find(Params, Name);
      if (It == Params.end()) {
        AddText(Name);
        continue;
      }
      bool IsRaw = IsOperand || IsPaste(SkipWhite(I));
      M.Body.push_back({IsRaw ? MacroPiece::RawArg : MacroPiece::Arg, "",
                        unsigned(It - Params.begin())});
      continue;
    }
    if (isDigit(C)) {
      size_t End = I + 1;
      if (C == '0' && End < N && (Text[End] == 'x' || Text[End] == 'X')) {
        ++End;
        while (End < N && isHexDigit(Text[End]))
          ++End;
      } else {
        while (End < N && isDigit(Text[End]))
          ++End;
      }
      AddText(Text.slice(I, End));
      I = End;
      continue;
    }
    if (C == '"' || C == '\'') {
      size_t End = I + 1;
      while (End < N && Text[End] != C)
        End += Text[End] == '\\' && End + 1 < N ? 2 : 1;
      End = std::min(End + 1, N);
      AddText(Text.slice(I, End));
      I = End;
      continue;
    }
    if (uint8_t(C) >= 0x80 || uint8_t(C) < ' ' || C == 0x7F) {
      size_t Len = 1;
      while (I + Len < N && (Text[I + Len] & 0xC0) == 0x80)
        ++Len;
      unknownCharacter(Text.substr(I, Len));
      I += Len;
      continue;
    }
    size_t Len = C == '\\' && I + 1 < N ? 2 : 1;
    AddText(Text.substr(I, Len));
    I += Len;
  }
}

void Preprocessor::unknownCharacter(StringRef C) {
  SmallVector<UTF16, 2> Units;
  utf8ToUtf16(C, Units);
  error(2018, "unknown character '0x" +
                  utohexstr(Units.empty() ? 0 : Units[0], /*LowerCase=*/true) +
                  "'");
}

void Preprocessor::addMacro(StringRef Name, Macro M) {
  if (Name == "defined") {
    warning(4117, "macro name 'defined' is reserved, #define ignored");
    return;
  }
  auto &Slot = Macros[Name];
  if (Slot && !(*Slot == M)) {
    warning(4005, "'" + Name + "' : redefinition");
    // A definition without a body keeps the old one.
    if (M.Body.empty())
      M.Body = Slot->Body;
  }
  Slot = std::make_shared<Macro>(std::move(M));
}

// "#define": the rest of the line.
void Preprocessor::define(StringRef Text) {
  Text = Text.ltrim(" \t\v\f");
  if (Text.empty() || !isIdentStart(Text[0]))
    return error(2007, "#define syntax");
  StringRef Name = Text.take_front(identLength(Text));
  Text = Text.drop_front(Name.size());
  Macro M;
  std::vector<std::string> Params;
  if (Text.consume_front("(")) {
    M.IsFunction = true;
    Text = Text.ltrim(" \t\v\f");
    if (!Text.consume_front(")")) {
      while (true) {
        Text = Text.ltrim(" \t\v\f");
        StringRef Param;
        bool IsRest = Text.consume_front("...");
        if (IsRest) {
          Param = "__VA_ARGS__";
        } else {
          if (!Text.empty() && isIdentStart(Text[0]))
            Param = Text.take_front(identLength(Text));
          Text = Text.drop_front(Param.size());
        }
        if (Param.empty()) {
          error(2010, "'" +
                          (Text.empty() ? std::string("\n")
                                        : Text.take_front(1).str()) +
                          "' : unexpected in formal parameter list");
          if (Text.empty())
            unexpectedEnd();
          return;
        }
        if (llvm::is_contained(Params, Param)) {
          error(2009, "reuse of macro formal '" + Param + "'");
          return;
        }
        Params.push_back(Param.str());
        Text = Text.ltrim(" \t\v\f");
        if (Text.consume_front(")"))
          break;
        if (!Text.consume_front(",")) {
          error(2010, "'" +
                          (Text.empty() ? std::string("\n")
                                        : Text.take_front(1).str()) +
                          "' : unexpected in formal parameter list");
          if (Text.empty())
            unexpectedEnd();
          return;
        }
      }
    }
    M.NumParams = unsigned(Params.size());
  } else if (!Text.empty() && !isWhite(Text[0])) {
    return error(2008, "'" + Text.take_front(1) +
                           "' : unexpected in macro definition");
  }
  parseBody(Text, Params, M);
  addMacro(Name, std::move(M));
}

void Preprocessor::scan(std::string &Out, bool IsFinal) {
  while (true) {
    Source &S = top();
    if (Out.size() > MaxOutput)
      fatal(1009, "compiler limit : macros nested too deeply");
    if (S.atEnd()) {
      if (S.IsAlone || (S.IsFile && S.IsMain))
        return;
      if (!S.IsFile) {
        pop();
        continue;
      }
      // The end of an included file.
      pop();
      Out += '\n';
      emitLine(Out);
      LineStart = true;
      continue;
    }
    char C = S.peek();
    if (C == '\n') {
      ++S.Pos;
      newline(S, Out);
      LineStart = true;
      continue;
    }
    if (isWhite(C)) {
      ++S.Pos;
      Out += C;
      continue;
    }
    if (LineStart && S.IsFile && C == '\\' && S.peek(1) == '\n') {
      skipSplices(S, Out);
      continue;
    }
    if (skipComment(S, Out))
      continue;
    if (S.IsFile) {
      if (C == '#' && LineStart) {
        ++S.Pos;
        directive(Out);
        LineStart = true;
        continue;
      }
      LineStart = false;
      if (C == Painted) {
        // It and the character after it disappear.
        S.Pos += 2;
        continue;
      }
      // (U+FEFF is one of its own characters too.)
      if ((C >= '\x01' && C <= '\x03') ||
          (StringRef(S.Text).substr(S.Pos).starts_with("\xEF\xBB\xBF") &&
           (!S.Pos || !identLength(StringRef(S.Text).substr(S.Pos - 1, 1)))))
        fatal(1011, "compiler limit : macro definition too big");
      if (C == '\x1a') { // The end of the file.
        S.Pos = S.Text.size();
        continue;
      }
    }
    if (C == Painted || isIdentStart(C)) {
      scanIdentifier(Out, IsFinal);
      continue;
    }
    if (isDigit(C)) {
      scanNumber(Out, IsFinal);
      continue;
    }
    if (C == '"' || C == '\'') {
      scanString(Out);
      continue;
    }
    if (C == '\\' && S.IsFile) {
      // A splice is not one here; what comes after it is no directive. The
      // character after it is not looked at.
      ++S.Pos;
      checkCutOff(S);
      Out += C;
      if (S.peek() == '\n') {
        ++S.Pos;
        Out += SpliceBreak;
        continue;
      }
      skipSplices(S, Out);
      checkCutOff(S);
      Out += S.peek();
      ++S.Pos;
      continue;
    }
    if (S.IsFile && C == '*' && S.peek(1) == '/') { // One token.
      Out += "*/";
      S.Pos += 2;
      continue;
    }
    if (C == '.' && S.peek(1) == '.') {
      size_t Dots = S.peek(2) == '.' ? 3 : 2;
      if (Dots == 2 && S.IsFile)
        error(2142, "ellipsis requires three periods");
      Out += "...";
      S.Pos += Dots;
      continue;
    }
    if (S.IsFile && StringRef("<>=+-*/%^!|&.").contains(C)) {
      // The start of a longer operator: a splice after it is one.
      ++S.Pos;
      skipSplices(S, Out);
      Out += C;
      continue;
    }
    if (C == '@' || C == '`')
      unknownCharacter(StringRef(&C, 1));
    else
      Out += C;
    ++S.Pos;
  }
}

//===-- Directives --------------------------------------------------------===//

void Preprocessor::emitLine(std::string &Out) {
  Source &F = file();
  Out += ("#line " + Twine(F.Line) + " \"").str();
  for (char C : F.Name) {
    if (C == '\\')
      Out += '\\';
    Out += C;
  }
  Out += "\"\n";
}

// The rest of a directive with its line break: comments are a space.
// A constant that the line cuts off ends there; in "#if" that is an error only
// if it is looked at.
std::string Preprocessor::readDirectiveLine(Source &S, std::string &Breaks,
                                            bool IsIf) {
  std::string Text;
  auto AddSpace = [&]() {
    if (Text.empty() || !isWhite(Text.back()))
      Text += ' ';
  };
  while (true) {
    skipSplices(S, Breaks);
    checkCutOff(S);
    char C = S.peek();
    if (C == '\n') {
      ++S.Pos;
      newline(S, Breaks);
      return Text;
    }
    if (isWhite(C)) {
      ++S.Pos;
      AddSpace();
      continue;
    }
    if (skipComment(S, Breaks)) {
      AddSpace();
      continue;
    }
    if (C == Painted) {
      S.Pos += 2;
      continue;
    }
    if (C == '"' || C == '\'') {
      Text += C;
      ++S.Pos;
      size_t Pos = S.Pos, TextSize = Text.size(), BreaksSize = Breaks.size();
      unsigned Line = S.Line;
      while (true) {
        skipSplices(S, Breaks);
        checkCutOff(S);
        char Ch = S.peek();
        if (Ch == '\n') {
          if (IsIf) {
            // Comments after it count then.
            S.Pos = Pos;
            S.Line = Line;
            Text.resize(TextSize);
            Breaks.resize(BreaksSize);
          } else {
            error(2001, "newline in constant");
            Text += C;
          }
          break;
        }
        Text += Ch;
        ++S.Pos;
        if (Ch == C)
          break;
        if (Ch == '\\') {
          skipSplices(S, Breaks);
          checkCutOff(S);
          if (S.peek() != '\n') {
            Text += S.peek();
            ++S.Pos;
          }
        }
      }
      continue;
    }
    Text += C;
    ++S.Pos;
    // The character after a backslash is not looked at.
    if (C == '\\' && S.peek() != '\n' && !S.atEnd()) {
      Text += S.peek();
      ++S.Pos;
    }
  }
}

// The rest of a directive that should be empty; it is not looked at.
void Preprocessor::readExtra(Source &S, std::string &Breaks,
                             StringRef Directive) {
  skipWhite(S, Breaks);
  if (S.peek() != '\n') {
    checkCutOff(S);
    warning(4067, "unexpected characters following '#" + Directive +
                      "' directive; newline expected");
  }
  // (With comments, but no constants.)
  while (S.peek() != '\n') {
    ++S.Pos;
    skipSplices(S, Breaks);
    while (skipComment(S, Breaks))
      skipSplices(S, Breaks);
    checkCutOff(S);
  }
  ++S.Pos;
  newline(S, Breaks);
}

// The rest of a directive, as it is.
std::string Preprocessor::readRawLine(Source &S, std::string &Breaks) {
  std::string Text;
  while (true) {
    skipSplices(S, Breaks);
    checkCutOff(S);
    char C = S.peek();
    ++S.Pos;
    if (C == '\n') {
      newline(S, Breaks);
      return Text;
    }
    Text += C;
  }
}

// After the "#".
void Preprocessor::directive(std::string &Out) {
  Source &S = top();
  std::string Breaks;
  skipWhite(S, Breaks);
  checkCutOff(S);
  // Messages for a directive are for its first line.
  if (S.peek() == '\n') { // No directive.
    Out += Breaks;
    return;
  }
  if (!isIdentStart(S.peek())) {
    // openrt: a line marker of a C preprocessor, which CMake gives llvm-rc
    // (rc.exe has no such directive).
    StringRef Rest = StringRef(S.Text).substr(S.Pos);
    StringRef Marker = Rest.take_until([](char C) { return C == '\n'; });
    if (S.IsMain && isLineMarker(Marker)) {
      S.Pos += Marker.size() + 1;
      ++S.Line;
      lineDirective(Marker.take_front(Marker.rfind('"') + 1), Out, Breaks);
      return;
    }
    StringRef Found = Marker.take_while(isDigit);
    if (Found.empty())
      Found = Marker.take_front(1);
    error(2019, "expected preprocessor command, found '" + Found + "'");
    (void)readRawLine(S, Breaks);
    Out += Breaks;
    return;
  }
  std::string Name = readIdentifier(S, Breaks);
  unsigned Line = S.Line;
  auto ReadRest = [&](bool IsIf = false) {
    return readDirectiveLine(S, Breaks, IsIf);
  };
  auto ReadName = [&]() {
    skipWhite(S, Breaks);
    return isIdentStart(S.peek()) ? readIdentifier(S, Breaks) : std::string();
  };
  auto Finish = [&]() { Out += Breaks; };
  // Runs something with the line number of the directive.
  auto AtLine = [&](function_ref<void()> F) {
    unsigned After = S.Line;
    S.Line = Line;
    F();
    S.Line = After;
  };

  if (Name == "define") {
    std::string Text = ReadRest();
    AtLine([&] { define(Text); });
    return Finish();
  }
  if (Name == "undef") {
    std::string Id = ReadName();
    if (Id.empty())
      warning(4006, "#undef expected an identifier");
    Macros.erase(Id);
    if (Id.empty() && S.peek() == '\n') {
      // The line break is taken for the name: the next line goes too.
      ++S.Pos;
      newline(S, Breaks);
      std::string Next;
      readExtra(S, Next, "undef");
    } else if (Id.empty()) {
      (void)readRawLine(S, Breaks);
    } else {
      readExtra(S, Breaks, "undef");
    }
    return Finish();
  }
  if (Name == "include")
    return include(Out, Breaks);
  if (Name == "line") {
    std::string Text = ReadRest(/*IsIf=*/true);
    return lineDirective(Text, Out, Breaks);
  }
  if (Name == "pragma") {
    std::string Text = readRawLine(S, Breaks);
    return pragma(Text, Out, Breaks);
  }
  if (Name == "error") {
    (void)readRawLine(S, Breaks);
    AtLine([&] { error(2188, ""); });
    return Finish();
  }
  if (Name == "ident") {
    skipWhite(S, Breaks);
    if (S.peek() == '"') {
      do
        ++S.Pos;
      while (S.peek() != '"' && S.peek() != '\n' && !S.atEnd());
      checkCutOff(S);
      if (S.peek() == '"')
        ++S.Pos;
      else
        error(2001, "newline in constant");
      readExtra(S, Breaks, "error");
    } else {
      warning(4079, "unexpected token 'newline'");
      (void)readRawLine(S, Breaks);
    }
    return Finish();
  }
  bool IsIfdef = Name == "ifdef" || Name == "ifndef";
  if (Name == "if" || IsIfdef) {
    bool Value = false;
    if (IsIfdef) {
      std::string Id = ReadName();
      if (Id.empty())
        fatal(1016, "#if[n]def expected an identifier");
      readExtra(S, Breaks, Name);
      Value = isDefined(Id) == (Name == "ifdef");
    } else {
      std::string Text = ReadRest(/*IsIf=*/true);
      AtLine([&] { Value = evaluate(Text); });
    }
    Conditions.push_back({Value});
    if (IsIfdef)
      Finish();
    else
      Out += '\n';
    if (!Value)
      skipInactive(Out, IsIfdef ? AfterFalseIfdef : AfterFalseIf);
    return;
  }
  if (Name == "elif" || Name == "else") {
    if (Conditions.empty())
      fatal(Name == "elif" ? 1018 : 1019, "unexpected '#" + Name + "'");
    if (Name == "else")
      readExtra(S, Breaks, "else");
    else
      (void)readRawLine(S, Breaks);
    Finish();
    // The block before was active.
    skipInactive(Out, Name == "else" ? AfterElse : AfterActive);
    return;
  }
  if (Name == "endif") {
    if (Conditions.empty())
      fatal(1020, "unexpected '#endif'");
    readExtra(S, Breaks, "endif");
    Conditions.pop_back();
    AtLine([&] {
      ++S.Line;
      emitLine(Out);
    });
    Out += StringRef(Breaks).drop_back(1);
    return;
  }
  fatal(1021, "invalid preprocessor command '" + Name + "'");
}

// Goes on to the "#else", "#elif" or "#endif" that ends the inactive block.
// (Whether rc.exe has a "#line" for it depends on how the block started.)
void Preprocessor::skipInactive(std::string &Out, InactiveKind Kind) {
  Source &S = top();
  unsigned Depth = 0;
  // Skips the rest of the line.
  auto SkipLine = [&]() {
    while (true) {
      skipSplices(S, Out);
      if (S.atEnd())
        unexpectedEnd();
      char C = S.peek();
      if (C == '\n') {
        ++S.Pos;
        newline(S, Out);
        return;
      }
      if (skipComment(S, Out))
        continue;
      if (C == '\x1a')
        unexpectedEnd();
      ++S.Pos;
      if (C == '\\') { // The character after it is not looked at.
        skipSplices(S, Out);
        if (!S.atEnd() && S.peek() != '\n')
          ++S.Pos;
        continue;
      }
      if (C != '"' && C != '\'')
        continue;
      while (true) {
        skipSplices(S, Out);
        if (S.atEnd())
          unexpectedEnd();
        char Ch = S.peek();
        if (Ch == '\n') {
          warning(4093, "unescaped newline in character constant in inactive "
                        "code");
          break;
        }
        if (Ch == '\x1a')
          unexpectedEnd();
        ++S.Pos;
        if (Ch == C)
          break;
        if (Ch == '\\') {
          skipSplices(S, Out);
          if (!S.atEnd() && S.peek() != '\n')
            ++S.Pos;
        }
      }
    }
  };
  while (true) {
    // The start of a line.
    while (true) {
      skipSplices(S, Out);
      if (isWhite(S.peek()))
        ++S.Pos;
      else if (!skipComment(S, Out))
        break;
    }
    if (S.atEnd()) {
      if (S.IsMain)
        fatal(1022, "expected '#endif'");
      unexpectedEnd();
    }
    if (S.peek() == '\x1a') {
      unexpectedEnd();
    }
    if (S.peek() != '#') {
      SkipLine();
      continue;
    }
    ++S.Pos;
    while (true) {
      skipSplices(S, Out);
      if (isWhite(S.peek()))
        ++S.Pos;
      else if (!skipComment(S, Out))
        break;
    }
    if (!isIdentStart(S.peek())) {
      SkipLine();
      continue;
    }
    std::string Name = readIdentifier(S, Out);
    if (Name == "if" || Name == "ifdef" || Name == "ifndef") {
      ++Depth;
      SkipLine();
      continue;
    }
    if (Name == "endif" && Depth) {
      --Depth;
      SkipLine();
      continue;
    }
    if (Depth || (Name != "endif" && Name != "else" && Name != "elif")) {
      SkipLine();
      continue;
    }
    if (Name == "endif") {
      std::string Breaks;
      unsigned Line = S.Line;
      readExtra(S, Breaks, "endif");
      std::swap(Line, S.Line);
      ++S.Line;
      if (Kind != AfterFalseIfdef)
        emitLine(Out);
      std::swap(Line, S.Line);
      Conditions.pop_back();
      Out += StringRef(Breaks).drop_back(Kind != AfterFalseIfdef);
      return;
    }
    if (Kind == AfterElse)
      fatal(1022, "expected '#endif'");
    // Once a block was taken the conditions are not looked at.
    if (Conditions.back().Taken) {
      SkipLine();
      continue;
    }
    std::string Breaks;
    unsigned Line = S.Line;
    std::string Text;
    bool Value = true;
    if (Name == "else")
      readExtra(S, Breaks, "else");
    else
      Text = readDirectiveLine(S, Breaks, /*IsIf=*/true);
    std::swap(Line, S.Line);
    if (Name == "elif")
      Value = evaluate(Text);
    if (Name == "elif") {
      ++S.Line;
      if (Kind == AfterFalseIf)
        emitLine(Out);
      else
        Out += '\n';
      std::swap(Line, S.Line);
      if (!Value) {
        Kind = AfterFalseIf;
        continue;
      }
    } else {
      std::swap(Line, S.Line);
      Out += StringRef(Breaks).drop_back(Kind == AfterFalseIf);
      if (Kind == AfterFalseIf)
        emitLine(Out);
    }
    Conditions.back().Taken = true;
    return;
  }
}

void Preprocessor::lineDirective(StringRef Text, std::string &Out,
                                 StringRef Breaks) {
  Source &F = file();
  Text = Text.ltrim();
  // Of readScript: that many lines were dropped.
  if (Text.consume_front("+")) {
    unsigned N = 0;
    Text.consumeInteger(10, N);
    F.Line += N - 1;
    // (At the start of the script nothing is in front of the line.)
    emitLine(Out);
    return;
  }
  std::string Expanded = withoutPaint(expandAlone(Text));
  Text = StringRef(Expanded).ltrim();
  StringRef Digits = Text.take_while(isDigit);
  unsigned N = 0;
  --F.Line;
  if (Digits.empty()) {
    error(2005, "#line expected a line number, found '" +
                    (Text.empty() ? StringRef("newline") : Text) + "'");
  } else {
    (void)Digits.getAsInteger(10, N);
    Text = Text.drop_front(Digits.size()).ltrim();
    if (!Text.empty() && Text[0] != '"') {
      error(2130, "#line expected a string containing the file name, found '" +
                      Text + "'");
      Digits = "";
    }
  }
  ++F.Line;
  if (Digits.empty()) {
    Out += Breaks;
    return;
  }
  if (Text.consume_front("\"")) {
    if (!Text.contains('"'))
      error(2001, "newline in constant");
    F.Name.clear();
    while (!Text.empty() && Text[0] != '"') {
      if (Text[0] == '\\' && Text.size() > 1)
        Text = Text.drop_front();
      F.Name.push_back(Text[0]);
      Text = Text.drop_front();
    }
  }
  F.Line = N + (Breaks.empty() ? 0 : unsigned(Breaks.size()) - 1);
  emitLine(Out);
}

void Preprocessor::pragma(StringRef Text, std::string &Out, StringRef Breaks) {
  // Comments may be between its tokens.
  std::string Plain;
  while (!Text.empty()) {
    auto [Before, After] = Text.split("/*");
    Plain += Before;
    Text = After.split("*/").second;
  }
  Text = StringRef(Plain).ltrim();
  if (!Text.consume_front_insensitive("code_page") || identLength(Text)) {
    Out += Breaks;
    return;
  }
  PragmaResult R = parseCodePage(Text, Opts.CodePage, /*IsC=*/true);
  Source &F = file();
  --F.Line;
  if (R.isFatal())
    fatal(R.Error, R.Text);
  if (R.Error)
    error(R.Error, R.Text);
  ++F.Line;
  if (R.Error) {
    Out += Breaks;
    return;
  }
  CodePage = R.CodePage;
  Out += ("#pragma code_page " + Twine(R.CodePage) + "\n").str();
  Out += Breaks;
}

// Opens a header; false to look on.
bool Preprocessor::tryInclude(StringRef Path) {
  sys::fs::file_status Status;
  std::string Native = Path.str();
#ifndef _WIN32
  std::replace(Native.begin(), Native.end(), '\\', '/');
#endif
  if (sys::fs::status(Native, Status) ||
      Status.type() == sys::fs::file_type::directory_file)
    return false;
  auto Buf = MemoryBuffer::getFile(Native, /*IsText=*/false,
                                   /*RequiresNullTerminator=*/false);
  if (!Buf)
    return false;
  if (Opts.OnRead)
    Opts.OnRead(Native);
  StringRef Bytes = (*Buf)->getBuffer();
  std::string Text;
  bool HasMark = Bytes.consume_front("\xEF\xBB\xBF");
  if (!HasMark && isUtf16Text(Bytes))
    Text = utf16BytesToUtf8(Bytes);
  else if (!decodeToUtf8(HasMark ? 65001 : CodePage, Bytes, Text))
    Msg.fatal((Path + "(1) : ").str(), 22105, "MultiByteToWideChar failed.");
  auto S = std::make_unique<Source>();
  // Carriage returns and null characters are dropped.
  for (char C : Text)
    if (C != '\r' && C != 0)
      S->Text.push_back(C);
  S->IsFile = true;
  S->Name = Path.str();
  S->Dir = dirOf(Path).str();
  Sources.push_back(std::move(S));
  return true;
}

void Preprocessor::include(std::string &Out, std::string Breaks) {
  Source &F = top();
  skipWhite(F, Breaks);
  checkCutOff(F);
  // The messages are for the line of the directive.
  unsigned Line = F.Line;
  std::string Operand;
  bool IsExpanded = F.peek() != '"' && F.peek() != '<';
  if (IsExpanded) {
    Operand = withoutPaint(expandAlone(readDirectiveLine(F, Breaks)));
    Operand = StringRef(Operand).trim(" \t\v\f").str();
  } else {
    // Neither comments nor escapes in a file name.
    char End = F.peek() == '"' ? '"' : '>';
    while (true) {
      skipSplices(F, Breaks);
      checkCutOff(F);
      if (F.peek() == '\n')
        break;
      Operand += F.peek();
      if (F.Text[F.Pos++] == End && Operand.size() > 1)
        break;
    }
  }
  unsigned NextLine = F.Line;
  F.Line = Line;
  auto Fail = [&](unsigned Code, const Twine &Text) {
    error(Code, Text);
    F.Line = NextLine;
    if (!IsExpanded)
      (void)readRawLine(F, Breaks);
    Out += Breaks;
  };
  if (Operand.empty() || (Operand[0] != '"' && Operand[0] != '<'))
    return Fail(2006, "#include expected a file name, found 'newline'");
  bool IsQuoted = Operand[0] == '"';
  size_t End = Operand.find(IsQuoted ? '"' : '>', 1);
  if (End == std::string::npos) {
    if (!IsQuoted)
      return Fail(2013, "missing '>'");
    error(2001, "newline in constant");
    End = Operand.size();
  }
  std::string Name = Operand.substr(1, End - 1);
  if (!IsQuoted)
    Name = StringRef(Name).trim().str();
  F.Line = NextLine;
  if (!IsExpanded)
    readExtra(F, Breaks, "include");
  else if (!StringRef(Operand).drop_front(End + 1).trim().empty())
    warning(4067, "unexpected characters following '#include' directive; "
                  "newline expected");
  NextLine = F.Line;
  F.Line = Line;
  auto Open = [&]() {
    if (Sources.size() > MaxIncludeDepth)
      return false;
    if (sys::path::is_absolute(Name) || StringRef(Name).starts_with("\\") ||
        StringRef(Name).starts_with("/"))
      return tryInclude(Name);
    // Next to the files that include it, the last one first.
    if (IsQuoted) {
      for (size_t I = Sources.size(); I-- > 0;)
        if (Sources[I]->IsFile && tryInclude(Sources[I]->Dir + Name))
          return true;
    }
    StringRef ScriptDir = dirOf(Opts.File);
    if (!IsQuoted && !ScriptDir.empty() && tryInclude((ScriptDir + Name).str()))
      return true;
    if (tryInclude(".\\" + Name))
      return true;
    for (const std::string &Dir : Opts.IncludeDirs)
      if (tryInclude(Dir + "\\" + Name))
        return true;
    return false;
  };
  if (!Open())
    fatal(1015, "cannot open include file '" + Name + "'.");
  F.Line = NextLine;
  Out += StringRef(Breaks).drop_back(1);
  LineStart = true;
  emitLine(Out);
}

//===-- "#if" -------------------------------------------------------------===//

// The expressions of rc.exe: 32-bit signed numbers; one shift, comparison or
// "?:" at a level; one sign, with no "+".
class IfExpression {
public:
  // Reports "RC<code>"; does not come back for a fatal one.
  using ReportFn = function_ref<void(unsigned, const Twine &, bool IsFatal)>;

  IfExpression(StringRef Text, ReportFn Report) : Text(Text), Report(Report) {
    next();
  }

  int32_t parse() {
    int32_t V = conditional();
    if (Kind == End)
      return V;
    if (Kind == Op && Operator == ")")
      Report(1012, "mismatched parenthesis : missing '('", true);
    // The token is read, what is after it is not.
    Extra = Text.trim().empty() ? 1 : 2;
    return V;
  }

  // Tokens after the expression, up to 2.
  unsigned Extra = 0;

private:
  enum { End, Number, Op } Kind = End;
  StringRef Text, Operator;
  int32_t Value = 0;
  unsigned Depth = 0;
  ReportFn Report;

  void invalid() { Report(1017, "invalid integer constant expression", true); }

  void number() {
    unsigned Radix = 10;
    if (Text.starts_with_insensitive("0x")) {
      Radix = 16;
      Text = Text.drop_front(2);
      if (Text.empty() || !isHexDigit(Text[0]))
        Report(2153, "hex constants must have at least 1 hex digit", false);
    } else if (Text[0] == '0') {
      Radix = 8;
    }
    uint64_t V = 0;
    bool TooBig = false;
    while (!Text.empty() &&
           (Radix == 16 ? isHexDigit(Text[0]) : isDigit(Text[0]))) {
      unsigned D = hexDigitValue(Text[0]);
      if (D >= Radix)
        Report(2020, "illegal digit " + Twine(D) + " for base 8", false);
      V = V * Radix + D;
      if (V > (Radix == 10 ? 0x7FFFFFFFU : 0xFFFFFFFFU)) {
        TooBig = true;
        V &= 0xFFFFFFFF;
      }
      Text = Text.drop_front();
    }
    if (Radix != 16 && Text.consume_front("."))
      Text = Text.drop_while(isDigit);
    if (Radix != 16 && !Text.empty() && toLower(Text[0]) == 'e') {
      Text = Text.drop_front();
      if (!Text.empty() && (Text[0] == '+' || Text[0] == '-'))
        Text = Text.drop_front();
      Text = Text.drop_while(isDigit);
    }
    if (TooBig)
      Report(2177, "constant too big", false);
    bool HasU = false, HasL = false;
    while (!Text.empty()) {
      char C = toLower(Text[0]);
      if ((C != 'u' || HasU) && (C != 'l' || HasL))
        break;
      (C == 'u' ? HasU : HasL) = true;
      Text = Text.drop_front();
    }
    Kind = Number;
    Value = int32_t(uint32_t(V));
  }

  void character() {
    Text = Text.drop_front();
    unsigned Count = 0;
    Value = 0;
    while (true) {
      if (Text.empty()) {
        Report(2016, "no closing single quote", false);
        break;
      }
      char C = Text[0];
      Text = Text.drop_front();
      if (C == '\'')
        break;
      uint32_t V = uint8_t(C);
      if (V >= 0x80) {
        // A character of the text.
        SmallVector<UTF16, 4> Units;
        size_t Len = 1;
        while (Len <= Text.size() && (Text[Len - 1] & 0xC0) == 0x80)
          ++Len;
        utf8ToUtf16((StringRef(&C, 1) + Text.take_front(Len - 1)).str(), Units);
        Text = Text.drop_front(Len - 1);
        V = Units.empty() ? 0 : Units[0];
      }
      if (C == '\\' && !Text.empty()) {
        C = Text[0];
        Text = Text.drop_front();
        V = uint8_t(C);
        switch (C) {
        case 'n':
          V = '\n';
          break;
        case 't':
          V = '\t';
          break;
        case 'v':
          V = '\v';
          break;
        case 'b':
          V = '\b';
          break;
        case 'r':
          V = '\r';
          break;
        case 'f':
          V = '\f';
          break;
        case 'a':
          V = '\a';
          break;
        case 'x':
          if (Text.empty() || !isHexDigit(Text[0]))
            Report(2153, "hex constants must have at least 1 hex digit", false);
          V = 0;
          for (unsigned N = 0; N != 3 && !Text.empty() && isHexDigit(Text[0]);
               ++N) {
            V = V * 16 + hexDigitValue(Text[0]);
            Text = Text.drop_front();
          }
          V &= 0xFF;
          break;
        default:
          if (C < '0' || C > '7')
            break;
          V = C - '0';
          for (unsigned N = 0;
               N != 2 && !Text.empty() && Text[0] >= '0' && Text[0] <= '7';
               ++N) {
            V = V * 8 + (Text[0] - '0');
            Text = Text.drop_front();
          }
          V &= 0xFF;
        }
      }
      if (!Count++)
        Value = int32_t(V);
    }
    if (!Count)
      Report(2137, "empty character constant", false);
    if (Count > 1)
      Report(2015, "too many chars in constant", false);
    Kind = Number;
  }

  void next() {
    Text = Text.ltrim(" \t\v\f\n");
    if (Text.empty()) {
      Kind = End;
      return;
    }
    char C = Text[0];
    if (isDigit(C) || (C == '.' && Text.size() > 1 && isDigit(Text[1])))
      return number();
    if (isIdentStart(C)) { // A name that is no macro is 0.
      Text = Text.drop_front(identLength(Text));
      Kind = Number;
      Value = 0;
      return;
    }
    if (C == '\'')
      return character();
    Kind = Op;
    size_t Len = 1;
    if (C == '"') {
      while (Len < Text.size() && Text[Len] != '"')
        Len += Text[Len] == '\\' ? 2 : 1;
      if (Len >= Text.size())
        Report(2001, "newline in constant", false);
      Len = std::min(Len + 1, Text.size());
    } else if (uint8_t(C) >= 0x80) {
      unknownChar();
      return next();
    } else if (C == '@' || C == '`') {
      unknownChar();
      return next();
    } else {
      for (StringRef Two :
           {"&&", "||", "==", "!=", "<=", ">=", "<<", ">>", "++", "--"})
        if (Text.starts_with(Two))
          Len = 2;
    }
    Operator = Text.take_front(Len);
    Text = Text.drop_front(Len);
  }

  void unknownChar() {
    size_t Len = 1;
    while (Len < Text.size() && (Text[Len] & 0xC0) == 0x80)
      ++Len;
    SmallVector<UTF16, 2> Units;
    utf8ToUtf16(Text.take_front(Len), Units);
    Report(2018,
           "unknown character '0x" +
               utohexstr(Units.empty() ? 0 : Units[0], /*LowerCase=*/true) +
               "'",
           false);
    Text = Text.drop_front(Len);
  }

  bool is(StringRef O) const { return Kind == Op && Operator == O; }
  bool take(StringRef O) {
    if (!is(O))
      return false;
    next();
    return true;
  }

  int32_t primary() {
    if (Kind == Number) {
      int32_t V = Value;
      next();
      return V;
    }
    if (!is("(")) {
      invalid();
      return 0;
    }
    if (++Depth > 1000)
      Report(1017, "invalid integer constant expression", true);
    next();
    int32_t V = conditional();
    if (!take(")"))
      Report(1012, "mismatched parenthesis : missing ')'", true);
    --Depth;
    return V;
  }
  int32_t unary() {
    if (take("-"))
      return int32_t(0U - uint32_t(primary()));
    if (take("~"))
      return ~primary();
    if (take("!"))
      return !primary();
    return primary();
  }
  int32_t multiplicative() {
    int32_t V = unary();
    while (is("*") || is("/") || is("%")) {
      char O = Operator[0];
      next();
      int32_t R = unary();
      if (O == '*')
        V = int32_t(uint32_t(V) * uint32_t(R));
      else if (!R)
        V = 0;
      else if (R == -1)
        V = O == '/' ? int32_t(0U - uint32_t(V)) : 0;
      else
        V = O == '/' ? V / R : V % R;
    }
    return V;
  }
  int32_t additive() {
    int32_t V = multiplicative();
    while (is("+") || is("-")) {
      bool Add = Operator == "+";
      next();
      uint32_t R = uint32_t(multiplicative());
      V = int32_t(Add ? uint32_t(V) + R : uint32_t(V) - R);
    }
    return V;
  }
  int32_t shift() {
    int32_t V = additive();
    if (take("<<"))
      return int32_t(uint32_t(V) << (additive() & 31));
    if (take(">>"))
      return V >> (additive() & 31);
    return V;
  }
  int32_t relational() {
    int32_t V = shift();
    if (take("<"))
      return V < shift();
    if (take(">"))
      return V > shift();
    if (take("<="))
      return V <= shift();
    if (take(">="))
      return V >= shift();
    return V;
  }
  int32_t equality() {
    int32_t V = relational();
    if (take("=="))
      return V == relational();
    if (take("!="))
      return V != relational();
    return V;
  }
  int32_t bitAnd() {
    int32_t V = equality();
    while (take("&"))
      V &= equality();
    return V;
  }
  int32_t bitXor() {
    int32_t V = bitAnd();
    while (take("^"))
      V ^= bitAnd();
    return V;
  }
  int32_t bitOr() {
    int32_t V = bitXor();
    while (take("|"))
      V |= bitXor();
    return V;
  }
  int32_t logicalAnd() {
    int32_t V = bitOr();
    while (take("&&")) {
      int32_t R = bitOr();
      V = V && R;
    }
    return V;
  }
  int32_t logicalOr() {
    int32_t V = logicalAnd();
    while (take("||")) {
      int32_t R = logicalAnd();
      V = V || R;
    }
    return V;
  }
  int32_t conditional() {
    int32_t V = logicalOr();
    if (!take("?"))
      return V;
    int32_t True = logicalOr();
    int32_t False = 0;
    if (take(":"))
      False = logicalOr();
    return V ? True : False;
  }
};

bool Preprocessor::evaluate(StringRef Text) {
  std::string Expanded = withoutPaint(expandAlone(Text, /*IsIf=*/true));
  auto Report = [&](unsigned Code, const Twine &T, bool IsFatal) {
    if (IsFatal)
      fatal(Code, T);
    error(Code, T);
  };
  IfExpression E(Expanded, Report);
  bool Value = E.parse();
  for (unsigned I = 0; I != E.Extra; ++I)
    warning(4067, "unexpected characters following '#if/#elif' directive; "
                  "newline expected");
  return Value;
}

std::string Preprocessor::run(std::string Script) {
  StringSet<> Undefined;
  for (const std::string &Name : Opts.Undefines)
    Undefined.insert(Name);
  // The definitions are lines in front of the script for rc.exe; the messages
  // have no line. The predefined macros come last.
  std::vector<std::string> Defines = Opts.Defines;
  Defines.push_back("RC_INVOKED");
  Defines.push_back("_WIN32");
  for (const std::string &Define : Defines) {
    auto [Name, Value] = StringRef(Define).split('=');
    if (Undefined.contains(Name) || Name.empty())
      continue;
    Macro M;
    if (!StringRef(Define).contains('='))
      Value = "1";
    char Quote = 0;
    for (size_t I = 0; I < Value.size(); ++I) {
      if (Value[I] == '\\')
        ++I;
      else if (Quote ? Value[I] == Quote : Value[I] == '"' || Value[I] == '\'')
        Quote = Quote ? 0 : Value[I];
    }
    if (Quote)
      Msg.error(Opts.File + "(1) : ", 2001, "newline in constant");
    parseBody(Value, {}, M);
    addMacro(Name, std::move(M));
  }

  auto S = std::make_unique<Source>();
  S->Text = std::move(Script);
  S->IsFile = S->IsMain = true;
  S->Name = Opts.File;
  S->Dir = dirOf(Opts.File).str();
  Sources.push_back(std::move(S));
  std::string Out;
  emitLine(Out);
  scan(Out, /*IsFinal=*/true);
  if (!Conditions.empty())
    fatal(1022, "expected '#endif'");
  return Out;
}

} // namespace

std::string preprocessRcScript(StringRef Bytes,
                               const RcPreprocessorOptions &Opts) {
  Messages Msg(Opts);
  // The output of a C preprocessor has the positions of its lines.
  bool HasMarkers = false;
  if (!Opts.NoPreprocess && !isUtf16Text(Bytes))
    for (StringRef Rest = Bytes; !Rest.empty() && !HasMarkers;) {
      auto [Line, Next] = Rest.split('\n');
      Rest = Next;
      StringRef L = Line;
      HasMarkers = L.consume_front("# ") && isLineMarker(L);
    }
  std::string Text = ScriptReader(Opts, Msg).run(
      Bytes, /*KeepLines=*/Opts.NoPreprocess || HasMarkers);
  if (!Opts.NoPreprocess)
    Text = Preprocessor(Opts, Msg).run(std::move(Text));
  outs().flush();
  Msg.endIfErrors();
  return Text;
}

RcScript readPreprocessed(StringRef Preprocessed,
                          const RcPreprocessorOptions &Opts) {
  RcScript R;
  Messages Msg(Opts);
  // The characters 7F and U+FFFF end the text for rc.exe, U+E000 and U+FEFF are
  // dropped.
  Preprocessed = Preprocessed.take_until([](char C) { return C == 0x7F; });
  Preprocessed = Preprocessed.take_front(Preprocessed.find("\xEF\xBF\xBF"));
  std::string Kept;
  if (Preprocessed.contains("\xEE\x80\x80") ||
      Preprocessed.contains("\xEF\xBB\xBF")) {
    for (size_t I = 0; I < Preprocessed.size();) {
      StringRef Rest = Preprocessed.substr(I);
      if (Rest.starts_with("\xEE\x80\x80") ||
          Rest.starts_with("\xEF\xBB\xBF")) {
        I += 3;
        continue;
      }
      Kept += Preprocessed[I++];
    }
    Preprocessed = Kept;
  }
  std::string File = Opts.File;
  unsigned Line = 1;
  // The text of C headers and sources is not read.
  bool IsSkipped = false;
  while (!Preprocessed.empty()) {
    size_t End = std::min(Preprocessed.find_first_of(StringRef("\n\xFF")),
                          Preprocessed.size() - 1) +
                 1;
    StringRef L = Preprocessed.take_front(End);
    Preprocessed = Preprocessed.drop_front(End);
    StringRef D = L.ltrim(" \t\v\f");
    if (!D.consume_front("#")) {
      if (!IsSkipped) {
        R.Lines.push_back({R.Text.size(), File, Line});
        R.Text += L;
        if (Opts.NoPreprocess && L.ends_with("\\\n"))
          R.Text.back() = SpliceBreak;
      }
      ++Line;
      continue;
    }
    D = D.trim(" \t\v\f\n\xFF");
    if (D.consume_front("pragma")) {
      D = D.ltrim();
      if (D.consume_front_insensitive("code_page")) {
        std::string Value = Opts.NoPreprocess ? D.str() : ("(" + D + ")").str();
        PragmaResult P = parseCodePage(Value, Opts.CodePage);
        // rc.exe does not see a pragma that comes before any text: the code
        // page for escapes and narrow strings stays (observed: code_page(1251)
        // first, then STRINGTABLE "\xE9" is U+00E9).
        if (!P.Error && !IsSkipped && !R.Text.empty())
          R.CodePages.emplace_back(R.Text.size(), P.CodePage);
      }
      // (The preprocessor has an empty line after it.)
      if (Opts.NoPreprocess && !IsSkipped) {
        R.Lines.push_back({R.Text.size(), File, Line});
        R.Text += '\n';
      }
      ++Line;
      continue;
    }
    bool IsLine = D.consume_front("line");
    D = D.ltrim();
    unsigned N = 0;
    if (IsLine && D.starts_with("+")) {
      (void)D.drop_front().getAsInteger(10, N);
      Line += N;
      continue;
    }
    StringRef Digits = D.take_while(isDigit);
    StringRef Name = D.drop_front(Digits.size()).ltrim();
    if (Digits.getAsInteger(10, N) || (!IsLine && !Name.starts_with("\""))) {
      if (!Opts.NoPreprocess)
        Msg.fatal(File + "(" + std::to_string(Line) + ") : ", 2101,
                  "invalid directive in preprocessed RC file");
      // A directive is an empty line.
      if (!IsSkipped) {
        R.Lines.push_back({R.Text.size(), File, Line});
        R.Text += '\n';
      }
      ++Line;
      continue;
    }
    Line = N;
    if (!Name.consume_front("\""))
      continue;
    Name = Name.rsplit('"').first;
    File.clear();
    for (size_t I = 0; I < Name.size(); ++I) {
      if (Name[I] == '\\' && I + 1 < Name.size())
        ++I;
      File.push_back(Name[I]);
    }
    StringRef Ext = StringRef(File).rsplit('.').second;
    IsSkipped = Ext.equals_insensitive("h") || Ext.equals_insensitive("c");
  }
  return R;
}

} // namespace rc
} // namespace llvm
