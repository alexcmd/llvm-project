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
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/ADT/StringSet.h"
#include "llvm/ADT/StringSwitch.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/SaveAndRestore.h"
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
// Around text of a macro that is not read when its body is (see expand): an
// argument, and what "##" makes. No bytes of UTF-8 (a string may have any
// character of ASCII).
constexpr char OpaqueBegin = '\xFD', OpaqueEnd = '\xFE';
// The end of a file, also in a line comment or a constant, but not in a
// comment of the other kind or after a backslash.
constexpr char EndMark = '\x1a';
// rc.exe gives up here.
constexpr unsigned MaxIncludeDepth = 500, MaxConditions = 32;
// The limits of one outermost use of a macro (in a line of text, or of the
// macros in the operand of a directive): the depth of macros in the text and in
// the arguments of macros, the number of them, and their text. rc.exe gives up
// far earlier (62 macros, and some 16 KB of text), or not at all: it does not
// end for a macro that doubles itself 30 times and has no text.
constexpr size_t MaxMacroDepth = 256, MaxExpansions = 1 << 20,
                 MaxExpandedText = 1 << 24;
// The longest line of a script, and the longest identifier (with the line break
// and the end of the text in its buffer).
constexpr size_t MaxLineLength = 8272;
constexpr size_t MaxIdentifier = 4095;
// The longest name of a macro; one with a longer name is never found. In the
// operands of "#if", "#elif", "#include" and "#line", and as macro parameters,
// identifiers are cut off.
constexpr size_t MaxMacroName = 254, MaxDirectiveName = 31;

// Characters from U+0100 on are part of identifiers (so the macro "A" is not
// expanded in "A\u2019"), the ones from U+0080 to U+00FF are not.
bool isIdentStart(char C) {
  return isAlpha(C) || C == '_' || C == '$' ||
         (uint8_t(C) >= 0xC4 && uint8_t(C) <= 0xF4);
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
// The length in UTF-16 units; the first units.
size_t unitCount(StringRef S) {
  size_t N = 0;
  for (char C : S)
    N += (C & 0xC0) != 0x80 ? 1 + (uint8_t(C) >= 0xF0) : 0;
  return N;
}
StringRef takeUnits(StringRef S, size_t Count) {
  size_t I = 0;
  while (I < S.size()) {
    size_t N = 1;
    while (I + N < S.size() && (S[I + N] & 0xC0) == 0x80)
      ++N;
    size_t Units = 1 + (uint8_t(S[I]) >= 0xF0);
    if (Units > Count)
      break;
    Count -= Units;
    I += N;
  }
  return S.take_front(I);
}
bool isWhite(char C) {
  return C == ' ' || C == '\t' || C == '\v' || C == '\f' || C == '\r';
}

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
    if (Output && Opts.OnErrors)
      Opts.OnErrors(*Output);
    Opts.Exit(int(std::min(Code, 255U)));
    llvm_unreachable("the exit came back");
  }

  const RcPreprocessorOptions &Opts;
  unsigned Errors = 0;

public:
  /// The text of the second step as far as it goes.
  const std::string *Output = nullptr;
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
  // Text, a name or number next to "##", an argument (expanded, or as it is
  // next to "##"), "#" and "#@".
  enum KindTy { Text, Pasted, Arg, RawArg, String, Char } Kind;
  std::string Str;
  unsigned Index = 0;
  // "##" is between the piece before and this one.
  bool IsJoined = false;

  bool operator==(const MacroPiece &O) const {
    return Kind == O.Kind && Str == O.Str && Index == O.Index &&
           IsJoined == O.IsJoined;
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
  Preprocessor(const RcPreprocessorOptions &Opts, Messages &Msg,
               bool HasMarkers)
      : Opts(Opts), Msg(Msg), CodePage(Opts.CodePage), HasMarkers(HasMarkers) {}

  std::string run(std::string Script);

private:
  // A source of characters: a file or (Parent is set or not) the expansion of
  // a macro, or text of its own (the end of it is the end of the input).
  struct Source {
    std::string Text;
    size_t Pos = 0;
    std::shared_ptr<Macro> Expanding;
    bool IsFile = false, IsMain = false, IsAlone = false;
    // Alone, and the operand of a directive, the body of a macro, or an
    // argument of a macro.
    bool IsOperand = false, IsBody = false, IsArgument = false;
    // Of those two: the "(" that were looked at, and whether they are closed.
    DenseMap<size_t, bool> Closed;
    // Alone: what is read of it.
    const std::string *Out = nullptr;
    // A copy of the rest of one alone (see readOpenList).
    bool IsCopy = false;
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
  void pushMacro(std::unique_ptr<Source> S);
  [[noreturn]] void tooMuch() {
    fatal(10056, "compiler limit : out of macro expansion space");
  }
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
  // In the text of a macro a splice is one of a line break that came after two
  // backslashes and a splice (see readDirectiveLine).
  static bool isSplice(const Source &S) {
    return S.peek() == '\\' && S.peek(1) == (S.IsFile ? '\n' : SpliceBreak);
  }
  // Drops line splices; the line breaks go to Out, the ones in text that is
  // read again in front of the macro.
  void skipSplices(Source &S, std::string &Out) {
    while (isSplice(S)) {
      S.Pos += 2;
      if (S.IsFile || !AloneDepth)
        newline(S, Out);
      else
        MacroBreaks += '\n';
    }
  }
  // Whether a number starts with this ".".
  static bool isFraction(const Source &S) {
    if (S.peek() != '.')
      return false;
    size_t N = 1;
    while (S.IsFile && S.peek(N) == '\\' && S.peek(N + 1) == '\n')
      N += 2;
    return isDigit(S.peek(N));
  }
  // Whether only carriage returns are left in a file.
  static bool isAtLastReturns(const Source &S) {
    return S.IsFile &&
           StringRef(S.Text).find_first_not_of('\r', S.Pos) == StringRef::npos;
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
  // Drops one that starts in the text of a macro (made with "##"), and may end
  // after it.
  bool skipMadeComment(std::string &Out);

  // Reads the input up to the end of a source that is alone (Out gets text
  // that is read again) or of the script.
  void scan(std::string &Out, bool IsFinal);
  void scanIdentifier(std::string &Out, bool IsFinal);
  void useMacro(std::string Name, bool IsPainted, std::string &Out,
                bool IsFinal);
  void scanNumber(std::string &Out, std::string &Breaks, bool Check,
                  bool InArgument = false);
  void scanString(std::string &Out);
  std::string readIdentifier(Source &S, std::string &Breaks);

  // Macros.
  bool findOpenParen(bool &SawSpace, std::string &Breaks);
  std::vector<std::string> readArguments(StringRef Name, const Macro &M,
                                         std::string &Breaks,
                                         size_t &NumActual);
  enum AloneKind { ArgumentText, OperandText, IfText, BodyText };
  std::string expandAlone(StringRef Text, AloneKind Kind);
  std::string expand(Macro &M, ArrayRef<std::string> Args, size_t NumActual);
  std::string substitute(const Macro &M, ArrayRef<std::string> Args,
                         size_t NumActual, std::vector<std::string> &Expanded);
  // openrt RC-ARG-CUTOFF: an argument list that does not end in the text of
  // a macro while an argument of another one is expanded (see cutArgument).
  struct ArgCall {
    ArrayRef<std::string> Args, Expanded;
    size_t NumActual;
  };
  struct ArgFrame {
    // The macros with parameters being expanded in it, outermost first.
    SmallVector<const ArgCall *, 4> Calls;
    // When it is cut: what the arguments are, from it on.
    std::optional<std::vector<std::string>> Values;
  };
  std::vector<ArgFrame> ArgFrames;
  // An argument list that the operand of a directive ended.
  bool IsOpenInOperand = false;
  // "#" made a constant with no end: the rest of the line goes.
  bool IsLineDropped = false;
  // What a constant that "#" made has after its end: read after the macro.
  std::vector<std::string> Rests;
  std::string Rest;
  // readOpenList: where reading stops, and the list there: the arguments
  // (also empty ones) and the one being read.
  const Source *OpenStop = nullptr;
  bool IsOpenAtStop = false, IsOpenInString = false;
  std::vector<std::string> OpenArgs;
  std::string OpenArg;
  // The first of the texts it was read in.
  size_t OpenFirst = 0;
  bool inArgument() const;
  bool readOpenList(StringRef Name, const Macro &M,
                    std::vector<std::string> &Args, size_t &NumActual);
  std::vector<std::string> readOnInFile(StringRef Name, const Macro &M,
                                        std::string &Breaks,
                                        size_t &NumActual);
  void cutArgument(StringRef Name);
  void addExpandedArg(const Macro &M, StringRef Text, std::string &Out);
  StringRef macroAtEnd(StringRef Text) const;
  static bool hasArguments(Source &S);
  void define(StringRef Text,
              function_ref<std::string()> NextLine = nullptr);
  // The lines of the text of a directive (offset, line), and where in the
  // text of "#define" a message is about: rc.exe gives the line of that.
  std::vector<std::pair<size_t, unsigned>> DirectiveLines;
  const char *DirectiveText = nullptr, *DefineAt = nullptr;
  // The constants of "#define" that end with the line: rc.exe gives RC2001
  // where it reads them (offsets while the line is read, then places).
  std::vector<size_t> *Deferred2001 = nullptr;
  std::vector<const char *> Pending2001;
  void flush2001(const char *Upto);
  void addMacro(StringRef Name, Macro M);
  void unknownCharacter(StringRef C);
  void parseBody(StringRef Text, ArrayRef<std::string> Params, Macro &M);

  // Directives.
  void directive(std::string &Out);
  std::string readDirectiveLine(Source &S, std::string &Breaks,
                                bool IsIf = false, bool IsOperand = true);
  void ident(Source &S, std::string &Breaks);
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
  // Only blocks that are active count.
  void checkNesting() {
    if (Conditions.size() <= MaxConditions)
      return;
    --file().Line;
    fatal(1052, "compiler limit : #if or #ifdef blocks nested too deeply");
  }
  bool isDefined(StringRef Name) const { return Macros.count(Name); }
  const RcPreprocessorOptions &Opts;
  Messages &Msg;
  int CodePage;
  std::vector<std::unique_ptr<Source>> Sources;
  StringMap<std::shared_ptr<Macro>> Macros;
  std::vector<Condition> Conditions;
  bool InIf = false;
  // In the operand of "#if", "#elif", "#include" or "#line".
  bool InDirective = false;
  bool LineStart = true;
  // See MaxMacroDepth.
  size_t MacroDepth = 0, Expansions = 0, ExpandedText = 0;
  // Line breaks that were found in text that is read again.
  std::string MacroBreaks;
  unsigned AloneDepth = 0;
  // A line may be "#line +N" of the first step.
  const bool HasMarkers;
};

std::string Preprocessor::at() {
  for (auto &S : llvm::reverse(Sources)) {
    if (!S->IsFile)
      continue;
    unsigned Line = S->Line;
    if (DefineAt && DirectiveText) {
      size_t Offset = DefineAt - DirectiveText;
      for (const auto &[Start, L] : DirectiveLines)
        if (Start <= Offset)
          Line = L;
    }
    // (None for the line 0, of "#line 1".)
    return int(Line) <= 0 ? std::string()
                          : (S->Name + "(" + Twine(Line) + ") : ").str();
  }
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
  MacroDepth -= !top().IsFile;
  Sources.pop_back();
}

void Preprocessor::pushMacro(std::unique_ptr<Source> S) {
  if (!MacroDepth)
    Expansions = ExpandedText = 0;
  ExpandedText += S->Text.size();
  if (++MacroDepth > MaxMacroDepth)
    fatal(1009, "compiler limit : macros nested too deeply");
  if (++Expansions > MaxExpansions || ExpandedText > MaxExpandedText)
    tooMuch();
  Sources.push_back(std::move(S));
}

bool Preprocessor::skipComment(Source &S, std::string &Out) {
  if (!S.IsFile || S.peek() != '/')
    return false;
  size_t Start = S.Pos;
  unsigned StartLine = S.Line;
  size_t OutSize = Out.size();
  ++S.Pos;
  bool HasReturn = S.peek() == '\r';
  while (S.peek() == '\r')
    ++S.Pos;
  skipSplices(S, Out);
  char C = S.peek();
  if (C != '/' && C != '*') {
    if (!HasReturn)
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
      if (S.peek() == EndMark)
        unexpectedEnd();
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

bool Preprocessor::skipMadeComment(std::string &Out) {
  if (top().IsFile || top().peek() != '/')
    return false;
  // Not in an argument of a macro, which is read again later; not with a macro
  // in between.
  size_t Base = Sources.size() - 1;
  while (!Sources[Base]->IsFile && !Sources[Base]->IsAlone)
    --Base;
  if (!Sources[Base]->IsFile && !Sources[Base]->IsOperand)
    return false;
  char C = top().peek(1);
  for (size_t I = Sources.size() - 1; !C && I > Base; --I)
    C = Sources[I - 1]->peek();
  if (C != '/' && C != '*')
    return false;
  auto Next = [&]() -> char {
    while (top().atEnd() && !top().IsFile && !top().IsAlone)
      pop();
    skipSplices(top(), Out);
    checkCutOff(top());
    return top().peek();
  };
  for (unsigned I = 0; I != 2; ++I) {
    (void)Next();
    ++top().Pos;
  }
  while (true) {
    char Ch = Next();
    if (top().atEnd() || (C == '/' && Ch == '\n'))
      return true;
    ++top().Pos;
    if (C == '/')
      continue;
    if (Ch == '\n') {
      newline(top(), Out);
    } else if (Ch == '*' && Next() == '/') {
      ++top().Pos;
      return true;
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
  if (InDirective && unitCount(Name) > MaxDirectiveName) {
    StringRef Cut = takeUnits(Name, MaxDirectiveName);
    // (In the text of a macro the message has the whole name.)
    warning(4011, "identifier truncated to '" + (S.IsFile ? Cut : Name) + "'");
    Name.resize(Cut.size());
  }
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
    if (C == EndMark && S.IsFile)
      unexpectedEnd();
    ++S.Pos;
    Text.push_back(C);
    if (C == Quote)
      break;
    if (C == '\\') {
      // A splice is kept in the string, also after two backslashes and a
      // splice. (Not counted as a line.)
      char Break = S.IsFile ? '\n' : SpliceBreak;
      if (S.IsAlone && S.peek() == Break) { // Read again later.
        Text.pop_back();
        --S.Pos;
        skipSplices(S, Out);
        continue;
      }
      if (S.peek() != Break)
        skipSplices(S, Out);
      checkCutOff(S);
      if (S.peek() == Break) {
        ++S.Pos;
        Text.push_back(SpliceBreak);
        continue;
      }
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
void Preprocessor::scanNumber(std::string &Out, std::string &Breaks, bool Check,
                              bool InArgument) {
  Source &S = top();
  std::string Text;
  auto Next = [&]() {
    skipSplices(S, Breaks);
    // At the end of a macro a splice after it belongs to the number. (The end
    // of the file there is an error.)
    size_t I = Sources.size() - 1;
    for (; I && Sources[I]->atEnd() && !Sources[I]->IsFile &&
           !Sources[I]->IsAlone;
         --I)
      skipSplices(*Sources[I - 1], Breaks);
    if (isAtLastReturns(*Sources[I]))
      unexpectedEnd();
    return S.peek();
  };
  auto Take = [&]() {
    Text.push_back(S.peek());
    ++S.Pos;
  };
  char First = S.peek();
  Take();
  char C = Next();
  bool IsFloat = First == '.';
  if (First == '0' && (C == 'x' || C == 'X')) {
    // "0X" becomes "0x", but not in an argument as it is.
    Text.push_back(InArgument ? C : 'x');
    ++S.Pos;
    while (isHexDigit(Next()))
      Take();
  } else {
    while (isDigit(Next()))
      Take();
    if (Next() == '.') {
      IsFloat = true;
      Take();
      while (isDigit(Next()))
        Take();
    }
    C = Next();
    if (C == 'e' || C == 'E') {
      IsFloat = true;
      Take();
      if (Next() == '+' || Next() == '-')
        Take();
      if (Check && isDigit(Next()))
        error(2021, "expected exponent value, not '" + Twine(S.peek()) + "'");
      while (isDigit(Next()))
        Take();
    }
  }
  // One "U" and one "L"; of a float one "F" or "L".
  bool HasU = IsFloat, HasL = false;
  if (IsFloat && toLower(Next()) == 'f') {
    HasL = true;
    Take();
  }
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
  useMacro(std::move(Name), IsPainted, Out, IsFinal);
}

// A name in the text, before the top source.
void Preprocessor::useMacro(std::string Name, bool IsPainted, std::string &Out,
                            bool IsFinal) {
  while (true) {
    auto It = Macros.find(Name);
    if (IsPainted || It == Macros.end() || It->second->Active) {
      if (!IsFinal && (IsPainted || It != Macros.end()))
        Out += Painted;
      Out += Name;
      return;
    }
    std::shared_ptr<Macro> M = It->second;
    std::vector<std::string> Args;
    size_t NumActual = 0;
    if (M->IsFunction) {
      bool SawSpace = false;
      // (The line breaks of splices and comments come before it.)
      bool HasParen = findOpenParen(SawSpace, Out);
      bool HasArgs = false;
      if (HasParen && !hasArguments(top())) {
        if (inArgument()) {
          HasArgs = readOpenList(Name, *M, Args, NumActual);
          // A constant of it with no end goes on in the file, and the list.
          if (!HasArgs && IsOpenInString) {
            IsOpenInString = false;
            Args = readOnInFile(Name, *M, Out, NumActual);
            HasArgs = true;
          }
          // rc.exe cuts only when the argument being read is not empty.
          if (!HasArgs && !OpenArg.empty()) {
            cutArgument(Name);
            return;
          }
          // Else the list stays as text, as it was read (see cutArgument).
          if (!HasArgs) {
            Out += Name;
            Out += '(';
            for (const std::string &A : OpenArgs)
              Out += A + ",";
            for (size_t I = OpenFirst; I != Sources.size(); ++I)
              Sources[I]->Pos = Sources[I]->Text.size();
            return;
          }
        }
        if (!HasArgs) {
          --top().Pos;
          HasParen = false;
        }
      }
      if (!HasParen) {
        Out += Name;
        if (SawSpace)
          Out += ' ';
        return;
      }
      if (!HasArgs)
        Args = readArguments(Name, *M, Out, NumActual);
      if (IsOpenInOperand) {
        IsOpenInOperand = false;
        return;
      }
    }
    std::string Text = expand(*M, Args, NumActual);
    std::string After = std::move(Rest);
    Rest.clear();
    if (!After.empty()) {
      // Read again after the macro (rc.exe: with it not being expanded).
      Source &T = top();
      if (T.IsAlone) {
        T.Text.insert(T.Pos, After);
      } else {
        auto S = std::make_unique<Source>();
        S->Text = std::move(After);
        pushMacro(std::move(S));
      }
    }
    Source *Base = Sources.back().get();
    for (size_t I = Sources.size() - 1; !Base->IsFile && !Base->IsAlone;)
      Base = Sources[--I].get();
    if (Base->IsFile && IsLineDropped) {
      // rc.exe drops the rest of the line after a constant with no end that
      // "#" made.
      IsLineDropped = false;
      while (&top() != Base)
        pop();
      while (!Base->atEnd() && Base->peek() != '\n')
        ++Base->Pos;
      return;
    }
    if (Base->IsFile || Base->IsOperand) {
      auto S = std::make_unique<Source>();
      S->Text = std::move(Text);
      S->Expanding = M;
      ++M->Active;
      pushMacro(std::move(S));
      return;
    }
    // The text of a macro that is used in the body or an argument of another
    // one is not read again by itself, but with the text of that one. A macro
    // at its end may have its arguments after it.
    StringRef Next = macroAtEnd(Text);
    Out += StringRef(Text).drop_back(Next.size());
    if (Next.empty())
      return;
    if (Next == Name) { // It is still being expanded.
      StringRef Rest = StringRef(top().Text).substr(top().Pos);
      if (Rest.ltrim(" \t\v\f").starts_with("("))
        Out += Painted;
      Out += Next;
      return;
    }
    Name = Next.str();
  }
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
    if (isSplice(S)) {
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
                                                     std::string &Breaks,
                                                     size_t &NumActual) {
  std::vector<std::string> Args;
  std::string Arg;
  unsigned Depth = 0;
  // White space is one space, and none at the start; in text that is not read
  // it stays as it is.
  size_t Spaces = 0;
  bool IsOpaque = false;
  auto Add = [&](StringRef Text) {
    Arg.append(Spaces, ' ');
    Spaces = 0;
    Arg += Text;
  };
  // (White space at the start, for readOpenList.)
  bool Lead = false;
  auto AddSpace = [&]() {
    Lead |= Arg.empty();
    if (!Spaces && !Arg.empty() && Arg.back() != ' ')
      Spaces = 1;
  };
  auto Written = [&]() { return Lead && !Arg.empty() ? " " + Arg : Arg; };
  // The character after a backslash, also a line break (after a splice).
  auto TakeEscaped = [&](Source &S, std::string &Text) {
    skipSplices(S, Breaks);
    if (S.atEnd() ||
        (S.IsBody && (S.peek() == OpaqueBegin || S.peek() == OpaqueEnd)))
      return;
    Text.push_back(S.IsFile && S.peek() == '\n' ? SpliceBreak : S.peek());
    ++S.Pos;
  };
  // An empty argument is none (the ones after it come forward).
  std::vector<std::string> All;
  auto Finish = [&]() {
    All.push_back(Written());
    if (!Arg.empty())
      Args.push_back(std::move(Arg));
    Arg.clear();
    Spaces = 0;
    Lead = false;
  };
  while (true) {
    Source &S = top();
    if (S.atEnd()) {
      if (&S == OpenStop) {
        IsOpenAtStop = true;
        OpenArgs = std::move(All);
        OpenArg = Written();
        return {};
      }
      // rc.exe: the operand of a directive ends; the macro is nothing.
      if (S.IsAlone && S.IsOperand) {
        IsOpenInOperand = true;
        return {};
      }
      if (S.IsFile || S.IsAlone)
        unexpectedEnd();
      pop();
      continue;
    }
    char C = S.peek();
    if (S.IsBody && (C == OpaqueBegin || C == OpaqueEnd)) {
      // All of it belongs to the argument, with commas and parentheses.
      IsOpaque = C == OpaqueBegin;
      ++S.Pos;
      continue;
    }
    if (isWhite(C) || C == '\n') {
      if (IsOpaque)
        ++Spaces;
      else
        AddSpace();
      S.Line += C == '\n';
      ++S.Pos;
      continue;
    }
    if (isSplice(S)) {
      skipSplices(S, Breaks);
      continue;
    }
    if (C == EndMark && S.IsFile)
      unexpectedEnd();
    if (skipComment(S, Breaks)) {
      AddSpace();
      continue;
    }
    if (C == Painted || isIdentStart(C)) {
      bool IsPainted = C == Painted;
      if (IsPainted)
        ++S.Pos;
      std::string Id = readIdentifier(S, Breaks);
      auto It = Macros.find(Id);
      if (IsPainted || (!S.IsAlone && !S.IsCopy && It != Macros.end() &&
                        It->second->Active))
        Id.insert(0, 1, Painted);
      Add(Id);
      continue;
    }
    if (isDigit(C) || isFraction(S)) {
      std::string Number;
      scanNumber(Number, Breaks, /*Check=*/false, /*InArgument=*/true);
      Add(Number);
      continue;
    }
    if (C == '"' || C == '\'') {
      std::string Text(1, C);
      ++S.Pos;
      // (A constant that the text of a macro does not end goes on in what
      // comes after it, as for rc.exe.)
      Source *Q = &S;
      while (true) {
        skipSplices(*Q, Breaks);
        checkCutOff(*Q);
        if (Q->atEnd() && !Q->IsFile && !Q->IsAlone && !IsOpaque &&
            Sources.size() > 1) {
          // (Up to where readOpenList stops: rc.exe goes on in the file.)
          if (Q->IsCopy && Sources[Sources.size() - 2].get() == OpenStop) {
            IsOpenInString = true;
            Text.push_back(C);
            break;
          }
          pop();
          Q = &top();
          continue;
        }
        if (Q->atEnd() || Q->peek() == '\n' ||
            (IsOpaque && Q->peek() == OpaqueEnd)) {
          if (Q->IsFile)
            error(2001, "newline in constant");
          // (Not in an expanded argument: a "#" of it sees it open.)
          if (!IsOpaque || Q->peek() != OpaqueEnd)
            Text.push_back(C);
          break;
        }
        char Ch = Q->peek();
        if (Ch == EndMark && Q->IsFile)
          unexpectedEnd();
        ++Q->Pos;
        Text.push_back(Ch);
        if (Ch == C)
          break;
        if (Ch == '\\')
          TakeEscaped(*Q, Text);
      }
      Add(Text);
      continue;
    }
    ++S.Pos;
    if (C == '\\') {
      // The character after it is not looked at.
      std::string Text(1, C);
      TakeEscaped(S, Text);
      Add(Text);
      continue;
    }
    if (IsOpaque) {
      // Only text.
    } else if (C == '(') {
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
  NumActual = Args.size();
  if (Args.size() > M.NumParams)
    warning(4002, "too many actual parameters for macro '" + Name + "'");
  else if (Args.size() < M.NumParams)
    warning(4003, "not enough actual parameters for macro '" + Name + "'");
  // (Too many are expanded too.)
  if (Args.size() < M.NumParams)
    Args.resize(M.NumParams);
  return Args;
}

// Expands the macros in a text of its own.
std::string Preprocessor::expandAlone(StringRef Text, AloneKind Kind) {
  auto S = std::make_unique<Source>();
  S->Text = Text.str();
  S->IsAlone = true;
  S->IsOperand = Kind == OperandText || Kind == IfText;
  S->IsBody = Kind == BodyText;
  S->IsArgument = Kind == ArgumentText;
  Source *Alone = S.get();
  pushMacro(std::move(S));
  SaveAndRestore If(InIf, Kind == IfText);
  SaveAndRestore Depth(AloneDepth, AloneDepth + 1);
  std::string Out;
  Alone->Out = &Out;
  scan(Out, /*IsFinal=*/false);
  assert(&top() == Alone);
  (void)Alone;
  pop();
  return Out;
}

static std::string withoutPaint(StringRef Text) {
  std::string Out;
  for (char C : Text)
    if (C != Painted)
      Out.push_back(C);
  return Out;
}

// IsOpen: a constant of the text has no end (rc.exe: RC2001, see useMacro).
static std::string stringize(StringRef Text, bool &IsOpen) {
  std::string Out = "\"";
  char Quote = 0;
  for (size_t I = 0; I < Text.size(); ++I) {
    char C = Text[I];
    // (A quote after a backslash is taken for the end of the constant, too.)
    if (Quote && C == '\\')
      Out += C;
    if (!Quote && (C == '"' || C == '\''))
      Quote = C;
    else if (C == Quote)
      Quote = 0;
    if (C == '"')
      Out += '\\';
    Out += C;
  }
  // (Here a backslash takes the character after it.)
  char Open = 0;
  for (size_t I = 0; I < Text.size(); ++I) {
    char C = Text[I];
    if (C == '\\')
      ++I;
    else if (!Open && (C == '"' || C == '\''))
      Open = C;
    else if (C == Open)
      Open = 0;
  }
  IsOpen = Open;
  return Out + "\"";
}

// The body of a macro that is read stays a text of its own; an argument list
// that ends after it is read with what is around it.
bool Preprocessor::hasArguments(Source &S) {
  if (!S.IsBody && !S.IsArgument)
    return true;
  // (All in one go: a body may have many of them.)
  size_t Paren = S.Pos - 1;
  if (auto It = S.Closed.find(Paren); It != S.Closed.end())
    return It->second;
  SmallVector<size_t, 8> Open;
  for (size_t I = Paren; I < S.Text.size(); ++I) {
    char C = S.Text[I];
    if (C == OpaqueBegin) {
      I = S.Text.find(OpaqueEnd, I);
      if (I == std::string::npos)
        break;
    } else if (C == '"' || C == '\'') {
      for (++I; I < S.Text.size() && S.Text[I] != C; ++I)
        I += S.Text[I] == '\\';
    } else if (C == '\\') {
      ++I;
    } else if (C == '(') {
      Open.push_back(I);
      S.Closed[I] = false;
    } else if (C == ')') {
      S.Closed[Open.pop_back_val()] = true;
      if (Open.empty())
        break;
    }
  }
  return S.Closed[Paren];
}

// The text of a macro, which is read again where it is used (but see
// scanIdentifier). rc.exe reads a body once before that, without the arguments
// next to "##" and the names that "##" makes: with
//   #define CAT(a, b) a##b
//   #define ABC CAT(CAT(a, b), c)
// the body of ABC is "CAT(a,b)c" when it was read, and abc when it is used.
// (Used in the script itself, "CAT(CAT(a, b), c)" is CAT(a,b)c.) An expanded
// argument is not read, but a macro at the end of it may have its arguments
// after it.
std::string Preprocessor::expand(Macro &M, ArrayRef<std::string> Args,
                                 size_t NumActual) {
  std::vector<std::string> Expanded;
  Rests.emplace_back();
  std::string Text = substitute(M, Args, NumActual, Expanded);
  Rest = std::move(Rests.back());
  Rests.pop_back();
  ArgCall Call{Args, Expanded, NumActual};
  bool InFrame = M.IsFunction && !ArgFrames.empty();
  if (InFrame)
    ArgFrames.back().Calls.push_back(&Call);
  ++M.Active;
  std::string Out = expandAlone(Text, BodyText);
  --M.Active;
  if (InFrame)
    ArgFrames.back().Calls.pop_back();
  return Out;
}

// Whether the text being read is (in) the expansion of an argument: alone, or
// the body of a macro that is used there.
bool Preprocessor::inArgument() const {
  for (size_t I = Sources.size(); I--;) {
    const Source &S = *Sources[I];
    if (S.IsArgument)
      return !ArgFrames.empty();
    if (!S.IsBody)
      return false;
  }
  return false;
}

static std::string withoutOpaque(StringRef Text) {
  std::string Out;
  for (char C : Text)
    if (C != OpaqueBegin && C != OpaqueEnd)
      Out.push_back(C);
  return Out;
}

// An argument list that does not end in the text it is in, while an argument
// is expanded: rc.exe reads it on in the texts of the bodies around (not in the
// argument). True if it ends there; the arguments are read then. Else the
// list as it is at the end is in OpenArgs and OpenArg.
bool Preprocessor::readOpenList(StringRef Name, const Macro &M,
                                std::vector<std::string> &Args,
                                size_t &NumActual) {
  size_t Arg = Sources.size() - 1;
  while (!Sources[Arg]->IsArgument)
    --Arg;
  size_t First = Arg + 1 == Sources.size() ? Arg : Arg + 1;
  OpenFirst = First;
  // The texts are read in copies, after a stop.
  std::vector<std::unique_ptr<Source>> Real(
      std::make_move_iterator(Sources.begin() + First),
      std::make_move_iterator(Sources.end()));
  Sources.resize(First);
  auto Stop = std::make_unique<Source>();
  Stop->IsAlone = true;
  OpenStop = Stop.get();
  pushMacro(std::move(Stop));
  for (const std::unique_ptr<Source> &R : Real) {
    auto S = std::make_unique<Source>();
    S->Text = R->Text.substr(R->Pos);
    S->IsBody = true; // For the markers.
    S->IsCopy = true;
    pushMacro(std::move(S));
  }
  std::string Breaks;
  Args = readArguments(Name, M, Breaks, NumActual);
  OpenStop = nullptr;
  bool Ends = !IsOpenAtStop;
  IsOpenAtStop = false;
  if (Ends) {
    // What is left of the copies is left of the texts.
    for (size_t I = 0; I != Real.size(); ++I) {
      size_t Copy = First + 1 + I;
      size_t Left = Copy < Sources.size()
                        ? Sources[Copy]->Text.size() - Sources[Copy]->Pos
                        : 0;
      Real[I]->Pos = Real[I]->Text.size() - Left;
    }
  }
  while (Sources.size() > First)
    pop();
  for (std::unique_ptr<Source> &R : Real)
    Sources.push_back(std::move(R));
  return Ends;
}

// The list is read on in the rest of all the texts that are read alone, then
// in what is below them (the file); they keep what is left.
std::vector<std::string> Preprocessor::readOnInFile(StringRef Name,
                                                    const Macro &M,
                                                    std::string &Breaks,
                                                    size_t &NumActual) {
  size_t Base = Sources.size();
  while (Sources[Base - 1]->IsAlone)
    --Base;
  std::vector<std::unique_ptr<Source>> Real(
      std::make_move_iterator(Sources.begin() + Base),
      std::make_move_iterator(Sources.end()));
  Sources.resize(Base);
  for (const std::unique_ptr<Source> &R : Real) {
    auto S = std::make_unique<Source>();
    S->Text = R->Text.substr(R->Pos);
    S->IsBody = true; // For the markers.
    S->IsCopy = true;
    pushMacro(std::move(S));
  }
  std::vector<std::string> Args = readArguments(Name, M, Breaks, NumActual);
  for (size_t I = 0; I != Real.size(); ++I) {
    size_t Copy = Base + I;
    size_t Left = Copy < Sources.size()
                      ? Sources[Copy]->Text.size() - Sources[Copy]->Pos
                      : 0;
    Real[I]->Pos = Real[I]->Text.size() - Left;
  }
  while (Sources.size() > Base)
    pop();
  for (std::unique_ptr<Source> &R : Real)
    Sources.push_back(std::move(R));
  return Args;
}

// rc.exe, when that list stays open and the argument being read is not empty,
// as with
//   #define F(d) I(d\)
//   X(F(C:\out))
// (a backslash takes the character after it, so the list of I is open): it
// stops expanding that argument. It and the (actual) arguments after it are,
// in turn: for each macro with parameters that is being expanded in it,
// outermost first, its arguments and then their expansions (so "C:\out" and
// "C:\out"); the arguments of the open list that are complete (not empty);
// the text of the argument, with the open macro and all after it not expanded
// (its list as it was read, one space at the start of an argument that has
// some, none at the end); then the expansions of the arguments after it.
// With
//   #define W(x, y, z, u, v) S(x|y|z|u|v)
// W(F(I(a)), b, c, d, e) is "I(a)|a|I(a\)|b|c"; W(K(a) F(b) K(c), ...) with
// K(n) n is "b|b|a I(b\) K(c)|..."; with "#define F(n) I3(a, ,c" W(F(z), ...)
// is "z|z|a|I3(a,,c|b".
void Preprocessor::cutArgument(StringRef Name) {
  ArgFrame &F = ArgFrames.back();
  std::vector<std::string> &Values = F.Values.emplace();
  for (const ArgCall *C : F.Calls) {
    for (size_t I = 0; I != C->NumActual; ++I)
      Values.push_back(withoutOpaque(C->Args[I]));
    for (size_t I = 0; I != C->NumActual; ++I)
      Values.push_back(C->Expanded[I]);
  }
  for (StringRef A : OpenArgs)
    if (!A.empty())
      Values.push_back(A.drop_front(A[0] == ' ').str());
  // What was read of it, the list, and the rest of the argument.
  size_t Arg = Sources.size() - 1;
  while (!Sources[Arg]->IsArgument)
    --Arg;
  std::string Text;
  for (size_t I = Arg; I != Sources.size(); ++I)
    Text += *Sources[I]->Out;
  Text += Name;
  Text += '(';
  for (const std::string &A : OpenArgs)
    Text += A + ",";
  Text += OpenArg;
  Source &S = *Sources[Arg];
  if (Arg + 1 != Sources.size())
    Text += withoutOpaque(StringRef(S.Text).substr(S.Pos));
  // Nothing more of it is read.
  for (size_t I = Arg; I != Sources.size(); ++I)
    Sources[I]->Pos = Sources[I]->Text.size();
  Values.push_back(std::move(Text));
}

std::string Preprocessor::substitute(const Macro &M,
                                     ArrayRef<std::string> Args,
                                     size_t NumActual,
                                     std::vector<std::string> &Expanded) {
  std::string Out;
  auto AddOpaque = [&](StringRef Text) {
    Out += OpaqueBegin;
    Out += Text;
    Out += OpaqueEnd;
  };
  // All of them are expanded, with the messages, also the ones that are not
  // used like that, or too many (but see cutArgument).
  for (size_t I = 0; I != Args.size(); ++I) {
    ArgFrames.emplace_back();
    std::string Text = expandAlone(Args[I], ArgumentText);
    std::optional<std::vector<std::string>> Values =
        std::move(ArgFrames.back().Values);
    ArgFrames.pop_back();
    if (!Values) {
      Expanded.push_back(std::move(Text));
      continue;
    }
    // The arguments after it are expanded all the same, with their messages.
    std::vector<std::string> Later(Args.size());
    for (size_t K = I + 1; K < Args.size(); ++K) {
      ArgFrames.emplace_back();
      Later[K] = expandAlone(Args[K], ArgumentText);
      if (ArgFrames.back().Values) // (Not looked at further.)
        Later[K] = ArgFrames.back().Values->front();
      ArgFrames.pop_back();
    }
    for (size_t J = 0; I + J < std::max(NumActual, I + 1); ++J)
      Expanded.push_back(J < Values->size()
                             ? (*Values)[J]
                             : std::move(Later[I + 1 + J - Values->size()]));
    for (size_t J = Expanded.size(); J != Args.size(); ++J)
      Expanded.push_back("");
    break;
  }
  // Of the pieces that "##" joins: whether an argument is one of them.
  std::vector<bool> WithArg(M.Body.size());
  for (size_t I = 0; I != M.Body.size();) {
    size_t End = I + 1;
    while (End != M.Body.size() && M.Body[End].IsJoined)
      ++End;
    bool Has = false;
    for (size_t J = I; J != End; ++J)
      Has |= M.Body[J].Kind == MacroPiece::RawArg;
    for (size_t J = I; J != End; ++J)
      WithArg[J] = Has;
    I = End;
  }
  for (size_t I = 0; I != M.Body.size(); ++I) {
    const MacroPiece &P = M.Body[I];
    if (Out.size() > MaxExpandedText)
      tooMuch();
    // A name that "##" makes (and nothing else) is read with the body.
    std::string Name;
    size_t End = I;
    for (; End != M.Body.size() && (End == I || M.Body[End].IsJoined); ++End) {
      const MacroPiece &Q = M.Body[End];
      if (Q.Kind == MacroPiece::Pasted)
        Name += Q.Str;
      else if (Q.Kind == MacroPiece::RawArg && Q.Index < M.NumParams)
        Name += Args[Q.Index];
      else
        break;
    }
    if (End > I + 1 && (End == M.Body.size() || !M.Body[End].IsJoined) &&
        !Name.empty() && isIdentStart(Name[0]) &&
        identLength(Name) == Name.size()) {
      Out += Name;
      I = End - 1;
      continue;
    }
    // (The body may be of an older definition, see addMacro.)
    if (P.Kind > MacroPiece::Pasted && P.Index >= M.NumParams)
      continue;
    switch (P.Kind) {
    case MacroPiece::Text:
      Out += P.Str;
      break;
    case MacroPiece::Arg:
      addExpandedArg(M, Expanded[P.Index], Out);
      break;
    case MacroPiece::Pasted:
      // rc.exe: a name of the body that "##" does not make one name with
      // what is next to it is read with the body ("1##O" is 1 and O), unless
      // an argument was pasted there.
      if (!WithArg[I] && isIdentStart(P.Str[0]) &&
          identLength(P.Str) == P.Str.size())
        Out += P.Str;
      else
        AddOpaque(P.Str);
      break;
    case MacroPiece::RawArg:
      AddOpaque(Args[P.Index]);
      break;
    case MacroPiece::String:
      if (!Args[P.Index].empty()) {
        bool IsOpen = false;
        std::string Str = stringize(withoutPaint(Args[P.Index]), IsOpen);
        // rc.exe reads it again: where a backslash out of a constant of the
        // argument made it end early, what is after it is text again.
        size_t End = 1;
        while (End < Str.size() && Str[End] != '"')
          End += Str[End] == '\\' ? 2 : 1;
        if (End + 1 < Str.size()) {
          AddOpaque(StringRef(Str).take_front(End + 1));
          // (After the macro, see useMacro.)
          if (!Rests.empty())
            Rests.back() += StringRef(Str).drop_front(End + 1);
          else
            Out += StringRef(Str).drop_front(End + 1);
        } else {
          AddOpaque(Str);
        }
        if (IsOpen && !IsLineDropped) {
          error(2001, "newline in constant");
          IsLineDropped = true;
        }
      }
      break;
    case MacroPiece::Char:
      if (!Args[P.Index].empty())
        AddOpaque("'" + withoutPaint(Args[P.Index]) + "'");
      break;
    }
  }
  return Out;
}

// The name of a macro with parameters at the end of expanded text: its
// arguments may come after it.
StringRef Preprocessor::macroAtEnd(StringRef Text) const {
  size_t Start = Text.size();
  for (size_t I = 0; I < Text.size();) {
    char C = Text[I];
    size_t Length = 1;
    if (C == Painted) {
      Length += identLength(Text.substr(I + 1));
    } else if (isIdentStart(C)) {
      Length = identLength(Text.substr(I));
      if (I + Length == Text.size())
        Start = I;
    } else if (isDigit(C)) {
      while (I + Length < Text.size() && isAlnum(Text[I + Length]))
        ++Length;
    } else if (C == '\\') {
      ++Length;
    } else if (C == '"' || C == '\'') {
      while (I + Length < Text.size() && Text[I + Length] != C)
        Length += Text[I + Length] == '\\' ? 2 : 1;
      ++Length;
    }
    I += Length;
  }
  StringRef Name = Text.substr(Start);
  auto It = Macros.find(Name);
  return It != Macros.end() && It->second->IsFunction && !It->second->Active
             ? Name
             : StringRef();
}

void Preprocessor::addExpandedArg(const Macro &M, StringRef Text,
                                  std::string &Out) {
  StringRef Name = macroAtEnd(Text);
  if (!Name.empty() && Macros.find(Name)->second.get() == &M)
    Name = "";
  Out += OpaqueBegin;
  Out += Text.drop_back(Name.size());
  Out += OpaqueEnd;
  Out += Name;
}

// The body of a macro; its white space is single already, comments are gone.
void Preprocessor::parseBody(StringRef Text, ArrayRef<std::string> Params,
                             Macro &M) {
  // (A blank after a backslash belongs to the body.)
  StringRef Trimmed = Text.trim(" \t\v\f");
  size_t Slashes = Trimmed.size() - Trimmed.rtrim('\\').size();
  if (Slashes % 2 && Trimmed.end() != Text.end())
    Trimmed = StringRef(Trimmed.data(), Trimmed.size() + 1);
  Text = Trimmed;
  auto AddText = [&](StringRef S) {
    if (M.Body.empty() || M.Body.back().Kind != MacroPiece::Text)
      M.Body.push_back({MacroPiece::Text, "", 0, false});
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
  // Before "##" and a name or number an argument is not expanded, and after a
  // name and "##".
  auto IsBeforePaste = [&](size_t J) {
    J = SkipWhite(J);
    if (!IsPaste(J))
      return false;
    J = SkipWhite(J + 2);
    return J < N && (isIdentStart(Text[J]) || isDigit(Text[J]));
  };
  bool AfterName = false;
  // A name or number. (In a macro without parameters "##" makes text at once.)
  auto AddWord = [&](StringRef Word, bool IsPasted) {
    if (M.IsFunction && (IsPasted || IsPaste(SkipWhite(I))))
      M.Body.push_back({MacroPiece::Pasted, Word.str(), 0, IsPasted});
    else
      AddText(Word);
  };
  while (I < N) {
    char C = Text[I];
    DefineAt = Text.data() + I;
    flush2001(DefineAt);
    if (isWhite(C)) {
      I = SkipWhite(I);
      if (!IsPaste(I))
        AddText(" ");
      continue;
    }
    if (IsPaste(I)) {
      if (M.Body.empty()) {
        // rc.exe goes on at the second "#" of it, as at "#" ("##x" is RC2162
        // for x, "###" RC2160 twice).
        error(2160, "## cannot occur at the beginning of a macro definition");
        ++I;
        continue;
      }
      I = SkipWhite(I + 2);
      if (I >= N)
        error(2161, "## cannot occur at the end of a macro definition");
      AfterPaste = true;
      continue;
    }
    bool IsOperand = AfterPaste && AfterName;
    bool IsPasted = AfterPaste;
    AfterPaste = AfterName = false;
    if (C == '#') {
      size_t J = I + 1;
      bool IsChar = J < N && Text[J] == '@';
      J = SkipWhite(J + IsChar);
      size_t End =
          J + (J < N && isIdentStart(Text[J]) ? identLength(Text.substr(J)) : 0);
      auto It = llvm::find(Params, Text.slice(J, End));
      if (It == Params.end()) {
        // (At the line of what comes after the name: rc.exe has read it.)
        DefineAt = End < N ? Text.data() + End : nullptr;
        error(2162, "expected macro formal parameter");
        // With no name after it, rc.exe looks on for one (over constants, up
        // to a "#"): one that is no parameter is RC2162 again.
        for (size_t K = J; End == J && K < N && Text[K] != '#';) {
          if (Text[K] == '"' || Text[K] == '\'') {
            char Q = Text[K];
            for (++K; K < N && Text[K] != Q; ++K)
              K += Text[K] == '\\';
            ++K;
          } else if (!isIdentStart(Text[K])) {
            K += Text[K] == '\\' ? 2 : 1;
          } else {
            size_t NameEnd = K + identLength(Text.substr(K));
            if (!llvm::is_contained(Params, Text.slice(K, NameEnd))) {
              DefineAt = NameEnd < N ? Text.data() + NameEnd : nullptr;
              error(2162, "expected macro formal parameter");
            }
            break;
          }
        }
        I = J;
        continue;
      }
      M.Body.push_back({IsChar ? MacroPiece::Char : MacroPiece::String, "",
                        unsigned(It - Params.begin()), false});
      I = End;
      continue;
    }
    if (isIdentStart(C)) {
      size_t End = I + identLength(Text.substr(I));
      StringRef Name = Text.slice(I, End);
      I = End;
      auto It = llvm::find(Params, Name);
      AfterName = true;
      if (It == Params.end()) {
        AddWord(Name, IsPasted);
        continue;
      }
      bool IsRaw = IsOperand || IsBeforePaste(I);
      M.Body.push_back({IsRaw ? MacroPiece::RawArg : MacroPiece::Arg, "",
                        unsigned(It - Params.begin()), IsPasted});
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
      StringRef Number = Text.slice(I, End);
      I = End;
      AddWord(Number, IsPasted);
      // "##1x" is one word.
      AfterPaste = AfterName =
          IsPasted && M.IsFunction && I < N && isIdentStart(Text[I]);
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
  if (unitCount(Name) > MaxMacroName)
    return;
  auto &Slot = Macros[Name];
  if (Slot && !(*Slot == M)) {
    warning(4005, "'" + Name + "' : redefinition");
    // A definition without a body keeps the old one.
    if (M.Body.empty())
      M.Body = Slot->Body;
  }
  Slot = std::make_shared<Macro>(std::move(M));
}

// RC2001 for the constants up to there (all, with nullptr).
void Preprocessor::flush2001(const char *Upto) {
  while (!Pending2001.empty() && (!Upto || Pending2001.front() <= Upto)) {
    DefineAt = Pending2001.front();
    Pending2001.erase(Pending2001.begin());
    error(2001, "newline in constant");
  }
}

// "#define": the rest of the line. rc.exe reads a list of parameters on
// after one that is wrong: each character that is not a name where one is
// expected, or not "," or ")" after one, is RC2010 (a name there is one
// message), also the end of the line; then it reads the next line (see
// directive). ")" where a name is expected ends the list after its message.
// The macro is defined with the parameters it got.
void Preprocessor::define(StringRef Text,
                          function_ref<std::string()> NextLine) {
  Text = Text.ltrim(" \t\v\f");
  DefineAt = Text.data();
  if (Text.empty() || !isIdentStart(Text[0]))
    return error(2007, "#define syntax");
  StringRef Name = Text.take_front(identLength(Text));
  Text = Text.drop_front(Name.size());
  Macro M;
  std::vector<std::string> Params;
  // The lines after the one of the directive, if the list goes on there.
  std::string More;
  if (Text.consume_front("(")) {
    M.IsFunction = true;
    StringRef T = Text.ltrim(" \t\v\f");
    if (!T.consume_front(")")) {
      std::string Buf = Text.str() + "\n";
      size_t I = 0;
      // (")" is no name only after ",".)
      bool IsName = true, IsRest = false, AfterComma = false, Wrong = false;
      auto Unexpected = [&](StringRef C) {
        Wrong = true;
        DefineAt = More.empty() && I < Text.size() ? Text.data() + I : nullptr;
        error(2010, "'" + C + "' : unexpected in formal parameter list");
      };
      while (true) {
        if (I == Buf.size()) {
          if (!NextLine)
            unexpectedEnd();
          std::string Line = NextLine();
          More += Line + "\n";
          Buf += Line + "\n";
        }
        char C = Buf[I];
        if (C == ' ' || C == '\t' || C == '\v' || C == '\f') {
          ++I;
          continue;
        }
        StringRef Rest = StringRef(Buf).substr(I);
        if (IsName && (isIdentStart(C) || Rest.starts_with("..."))) {
          IsRest = Rest.starts_with("...");
          StringRef Param = IsRest ? "..." : Rest.take_front(identLength(Rest));
          I += Param.size();
          if (IsRest)
            Param = "__VA_ARGS__";
          if (unitCount(Param) >= MaxDirectiveName) {
            warning(4011, "identifier truncated to '(null)'");
            Param = takeUnits(Param, MaxDirectiveName);
          }
          IsName = false;
          if (llvm::is_contained(Params, Param)) {
            DefineAt = More.empty() ? Text.data() + I - 1 : nullptr;
            error(2009, "reuse of macro formal '" + Param + "'");
            continue;
          }
          Params.push_back(Param.str());
          continue;
        }
        if (!IsName && C == ')') {
          ++I;
          break;
        }
        if (!IsName && C == ',') {
          if (IsRest)
            Unexpected(",");
          ++I;
          IsName = AfterComma = true;
          continue;
        }
        if (!IsName && isIdentStart(C)) {
          Unexpected(Rest.take_front(1));
          I += identLength(Rest);
          continue;
        }
        if (IsName && C == ')' && !AfterComma) {
          ++I;
          break;
        }
        Unexpected(Rest.take_front(1));
        ++I;
        AfterComma |= IsName && C == ',';
        if (IsName && C == ')')
          break;
      }
      // The body: the rest of the line.
      if (More.empty()) {
        Text = Text.substr(std::min(I, Text.size()));
      } else {
        More = StringRef(Buf).slice(I, Buf.size() - 1).str();
        Text = More;
        DirectiveText = nullptr;
      }
      // After a wrong list the body may start in a constant of it.
      char Quote = 0;
      for (size_t J = 0; Wrong && J < Text.size(); ++J) {
        if (Text[J] == '\\')
          ++J;
        else if (!Quote && (Text[J] == '"' || Text[J] == '\''))
          Quote = Text[J];
        else if (Text[J] == Quote)
          Quote = 0;
      }
      if (Quote) {
        DefineAt = nullptr;
        error(2001, "newline in constant");
      }
    } else {
      Text = T;
    }
    M.NumParams = unsigned(Params.size());
  } else if (!Text.empty() && !isWhite(Text[0])) {
    DefineAt = Text.data();
    return error(2008, "'" + Text.take_front(1) +
                           "' : unexpected in macro definition");
  }
  parseBody(Text, Params, M);
  DefineAt = nullptr;
  addMacro(Name, std::move(M));
}

void Preprocessor::scan(std::string &Out, bool IsFinal) {
  auto AddMacroBreaks = [&]() {
    if (!IsFinal)
      return;
    Out += MacroBreaks;
    MacroBreaks.clear();
  };
  while (true) {
    Source &S = top();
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
      // White space in an argument is one space.
      if (!S.IsArgument || S.Pos < 2 || !isWhite(S.Text[S.Pos - 2]))
        Out += C;
      continue;
    }
    if (isSplice(S) && (!S.IsFile || LineStart)) {
      skipSplices(S, Out);
      continue;
    }
    // U+FEFF in front of a line.
    if (LineStart && S.IsFile &&
        StringRef(S.Text).substr(S.Pos).starts_with("\xEF\xBB\xBF")) {
      S.Pos += 3;
      continue;
    }
    if (skipComment(S, Out) || skipMadeComment(Out))
      continue;
    if (S.IsFile) {
      if (C == '#' && LineStart) {
        ++S.Pos;
        directive(Out);
        AddMacroBreaks();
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
      if (C == EndMark) {
        S.Pos = S.Text.size();
        continue;
      }
    }
    if (S.IsBody && C == OpaqueBegin) {
      size_t End = S.Text.find(OpaqueEnd, S.Pos);
      Out += StringRef(S.Text).slice(S.Pos + 1, End);
      S.Pos = End + 1;
      continue;
    }
    if (C == Painted || isIdentStart(C)) {
      scanIdentifier(Out, IsFinal);
      AddMacroBreaks();
      continue;
    }
    if (isDigit(C) || isFraction(S)) {
      scanNumber(Out, Out, IsFinal);
      continue;
    }
    if (C == '"' || C == '\'') {
      scanString(Out);
      continue;
    }
    if (C == '\\') {
      // A splice is not one here; what comes after it is no directive. The
      // character after it is not looked at.
      ++S.Pos;
      checkCutOff(S);
      Out += C;
      if (S.IsFile && S.peek() != '\n') {
        skipSplices(S, Out);
        checkCutOff(S);
      }
      if (S.atEnd() || (S.IsBody && S.peek() == OpaqueBegin))
        continue;
      char Next = S.peek();
      Out += S.IsFile && Next == '\n' ? SpliceBreak : Next;
      ++S.Pos;
      if ((Next == '\\' || Next == '\r') && isAtLastReturns(S))
        unexpectedEnd();
      continue;
    }
    if (S.IsFile && C == '*' && S.peek(1) == '/') { // One token.
      Out += "*/";
      S.Pos += 2;
      continue;
    }
    if (C == '.' && S.peek(1) == '.') {
      size_t Dots = S.peek(2) == '.' ? 3 : 2;
      if (Dots == 2 && S.IsFile &&
          StringRef(S.Text).find_first_not_of('\r', S.Pos + 2) ==
              StringRef::npos)
        unexpectedEnd();
      if (Dots == 2 && IsFinal)
        error(2142, "ellipsis requires three periods");
      Out += "...";
      S.Pos += Dots;
      continue;
    }
    if (S.IsFile && StringRef("<>=+-*/%^!|&.").contains(C)) {
      StringRef Rest = StringRef(S.Text).substr(S.Pos), Whole;
      for (StringRef Op :
           {"<<=", ">>=", "<=", ">=", "==", "!=", "+=", "-=", "*=", "/=", "%=",
            "^=", "|=", "&=", "++", "--", "->", "&&", "||"})
        if (Whole.empty() && Rest.starts_with(Op))
          Whole = Op;
      if (!Whole.empty()) {
        Out += Whole;
        S.Pos += Whole.size();
        continue;
      }
      // The start of a longer operator: a splice after it is one.
      ++S.Pos;
      skipSplices(S, Out);
      checkCutOff(S);
      Out += C;
      continue;
    }
    // (Not in text that is read again.)
    if (IsFinal && (C == '@' || C == '`'))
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
// if it is looked at. IsOperand is for all but "#define".
std::string Preprocessor::readDirectiveLine(Source &S, std::string &Breaks,
                                            bool IsIf, bool IsOperand) {
  std::string Text;
  SaveAndRestore Operand(InDirective, IsOperand);
  DirectiveLines.clear();
  auto AddSpace = [&]() {
    if (Text.empty() || !isWhite(Text.back()))
      Text += ' ';
  };
  // (Not counted as a line.)
  auto TakeEscaped = [&]() {
    Text += S.peek() == '\n' ? SpliceBreak : S.peek();
    ++S.Pos;
  };
  while (true) {
    skipSplices(S, Breaks);
    checkCutOff(S);
    if (DirectiveLines.empty() || DirectiveLines.back().second != S.Line)
      DirectiveLines.push_back({Text.size(), S.Line});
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
            if (Deferred2001)
              Deferred2001->push_back(TextSize - 1);
            else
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
          if (S.peek() != '\n' || !IsIf)
            TakeEscaped();
        }
      }
      continue;
    }
    if (IsOperand && isIdentStart(C)) {
      Text += readIdentifier(S, Breaks);
      continue;
    }
    if (IsOperand && isDigit(C)) {
      do {
        Text += S.peek();
        ++S.Pos;
        skipSplices(S, Breaks);
      } while (isAlnum(S.peek()));
      continue;
    }
    Text += C;
    ++S.Pos;
    // The character after a backslash is not looked at, but two backslashes
    // at the end of a line are one and a splice. An empty line after that is
    // the character: the line goes on after it.
    if (C == '\\') {
      skipSplices(S, Breaks);
      if (!S.atEnd() && (S.peek() != '\n' || !IsOperand))
        TakeEscaped();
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
    if (S.peek() == EndMark)
      unexpectedEnd();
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

// "#ident": a string is all it takes; anything else is only reported.
void Preprocessor::ident(Source &S, std::string &Breaks) {
  while (true) {
    skipWhite(S, Breaks);
    checkCutOff(S);
    char C = S.peek();
    size_t Length = 1;
    if (C == '\\') {
      error(2017, "illegal escape sequence");
    } else if (C == '@' || C == '`' || uint8_t(C) < ' ' ||
               (uint8_t(C) >= 0x7F && !isIdentStart(C))) {
      if (C == '\n' || C == EndMark)
        break;
      while ((S.peek(Length) & 0xC0) == 0x80)
        ++Length;
      unknownCharacter(StringRef(S.Text).substr(S.Pos, Length));
    } else {
      break;
    }
    S.Pos += Length;
  }
  char C = S.peek();
  StringRef Rest = StringRef(S.Text).substr(S.Pos);
  auto Unexpected = [&](const Twine &Token, size_t Length) {
    warning(4079, "unexpected token '" + Token + "'");
    S.Pos += Length;
  };
  if (C == '"' || C == '\'') {
    ++S.Pos;
    while (true) {
      skipSplices(S, Breaks);
      checkCutOff(S);
      char Ch = S.peek();
      if (Ch == '\n') {
        error(2001, "newline in constant");
        break;
      }
      ++S.Pos;
      if (Ch == C)
        break;
      if (Ch == '\\') {
        skipSplices(S, Breaks);
        if (!S.atEnd())
          ++S.Pos;
      }
    }
    if (C == '\'')
      Unexpected("int constant", 0);
  } else if (isIdentStart(C) || C == '\n') {
    Unexpected("newline", identLength(Rest));
  } else if (isDigit(C)) {
    std::string Number;
    scanNumber(Number, Breaks, /*Check=*/false);
    Unexpected("int constant", 0);
  } else {
    size_t Length = 1;
    for (StringRef Long : {"...", "&&", "||", "==", "!=", "<=", ">=", "<<",
                           ">>", "++", "--", "->"})
      if (Rest.starts_with(Long))
        Length = std::max(Length, Long.size());
    Unexpected(Rest.take_front(Length), Length);
  }
  readExtra(S, Breaks, "error");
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
  auto ReadRest = [&](bool IsIf = false, bool IsOperand = true) {
    return readDirectiveLine(S, Breaks, IsIf, IsOperand);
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
    std::vector<size_t> Constants;
    Deferred2001 = &Constants;
    std::string Text = ReadRest(/*IsIf=*/false, /*IsOperand=*/false);
    Deferred2001 = nullptr;
    for (size_t Offset : Constants)
      Pending2001.push_back(Text.data() + Offset);
    // The messages of the definition are at the line of what they are about,
    // a redefinition at its last line.
    unsigned After = S.Line, Lost = 0;
    S.Line = After - 1;
    DirectiveText = Text.data();
    // A list of parameters that goes on reads the next lines; rc.exe does
    // not count their line breaks then.
    auto NextLine = [&]() {
      flush2001(nullptr);
      unsigned Line = S.Line;
      S.Line = After - ++Lost;
      std::string More = ReadRest(/*IsIf=*/false, /*IsOperand=*/false);
      After = S.Line + Lost;
      S.Line = Line;
      return More;
    };
    define(Text, NextLine);
    if (!Pending2001.empty())
      DirectiveText = Text.data();
    flush2001(nullptr);
    DefineAt = DirectiveText = nullptr;
    S.Line = After - Lost;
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
    } else {
      if (Id.empty()) // One character is taken for the name.
        ++S.Pos;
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
    ident(S, Breaks);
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
      --S.Line; // Messages are for the last line of the operand.
      Value = evaluate(Text);
      ++S.Line;
    }
    Conditions.push_back({Value});
    if (IsIfdef)
      Finish();
    else
      Out += '\n';
    if (Value)
      checkNesting();
    else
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
      if (C == EndMark)
        unexpectedEnd();
      ++S.Pos;
      if (C == '\\') { // The character after it is not looked at.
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
        if (Ch == EndMark)
          unexpectedEnd();
        ++S.Pos;
        if (Ch == C)
          break;
        if (Ch == '\\' && !S.atEnd() && S.peek() != '\n')
          ++S.Pos;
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
    if (S.peek() == EndMark)
      unexpectedEnd();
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
      readExtra(S, Breaks, "endif");
      Conditions.pop_back();
      if (Kind == AfterFalseIfdef) {
        Out += Breaks;
      } else {
        Out += StringRef(Breaks).drop_back(1);
        emitLine(Out);
      }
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
    if (Name == "else") {
      readExtra(S, Breaks, "else");
      Out += StringRef(Breaks).drop_back(Kind == AfterFalseIf);
      if (Kind == AfterFalseIf)
        emitLine(Out);
    } else {
      unsigned FirstLine = S.Line;
      std::string Text = readDirectiveLine(S, Breaks, /*IsIf=*/true);
      unsigned NextLine = S.Line;
      S.Line = NextLine - 1;
      bool Value = evaluate(Text);
      S.Line = FirstLine + 1;
      if (Kind == AfterFalseIf)
        emitLine(Out);
      else
        Out += '\n';
      S.Line = NextLine;
      if (!Value) {
        Kind = AfterFalseIf;
        continue;
      }
    }
    Conditions.back().Taken = true;
    checkNesting();
    return;
  }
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
  std::string Number = Text.str();
  llvm::erase(Number, '\r');
  PragmaResult R = parseCodePage(Number, Opts.CodePage, /*IsC=*/true);
  Source &F = file();
  --F.Line;
  if (R.isFatal())
    fatal(R.Error, R.Text);
  if (R.Error)
    error(R.Error, R.Text);
  else if (Opts.Utf8Only)
    fatal(4215, "#pragma code_page is not allowed in UTF-8-only mode.");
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
  std::string Real;
  if (Opts.OverlayFile)
    Real = Opts.OverlayFile(Path);
  if (!Real.empty())
    Path = Real;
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
  // Null characters and carriage returns at the end of a line are dropped.
  // (Another carriage return ends a token, but is not written.)
  for (char C : Text) {
    if (C == 0)
      continue;
    if (C == '\n')
      S->Text.resize(StringRef(S->Text).rtrim('\r').size());
    S->Text.push_back(C);
  }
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
    std::string Text = readDirectiveLine(F, Breaks);
    SaveAndRestore Expanding(InDirective, true);
    SaveAndRestore AtLine(F.Line, Line);
    Operand = withoutPaint(expandAlone(Text, OperandText));
    Operand = StringRef(Operand).trim(" \t\v\f").str();
  } else {
    // Neither comments nor escapes in a file name.
    char End = F.peek() == '"' ? '"' : '>';
    while (true) {
      skipSplices(F, Breaks);
      checkCutOff(F);
      if (F.peek() == '\n')
        break;
      char C = F.peek();
      ++F.Pos;
      if (C == '\r' && End == '>')
        continue;
      Operand += C;
      if (C == End && Operand.size() > 1)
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
  if (!IsExpanded) {
    readExtra(F, Breaks, "include");
  } else if (!StringRef(Operand).drop_front(End + 1).trim().empty()) {
    F.Line = Line;
    warning(4067, "unexpected characters following '#include' directive; "
                  "newline expected");
    F.Line = NextLine;
  }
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

  // For "#line": the operand without an expression. Takes a plain number.
  bool lineNumber(unsigned &N) {
    if (Kind != Number || NumberKind != "int constant")
      return false;
    N = unsigned(Value);
    return true;
  }
  // What is found instead, and the rest of the text.
  StringRef found() const {
    return Kind == End          ? "newline"
           : Kind == Number     ? NumberKind
           : Operator[0] == '"' ? StringRef("string")
                                : Operator;
  }
  StringRef rest() const { return Text; }
  void nextToken() { next(); }

private:
  enum { End, Number, Op } Kind = End;
  StringRef Text, Operator;
  // Empty for a name.
  StringRef NumberKind;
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
    uint32_t V = 0;
    bool TooBig = false, IsFloat = false;
    while (!Text.empty() &&
           (Radix == 16 ? isHexDigit(Text[0]) : isDigit(Text[0]))) {
      unsigned D = hexDigitValue(Text[0]);
      if (D >= Radix)
        Report(2020, "illegal digit " + Twine(D) + " for base 8", false);
      uint32_t Next = V * Radix + D;
      // A decimal number is too big when its 32 bits get smaller or negative
      // with a digit (so 10000000000 is not).
      if (Radix == 10 ? Next < V || Next > 0x7FFFFFFF
                      : uint64_t(V) * Radix + D > 0xFFFFFFFF)
        TooBig = true;
      V = Next;
      Text = Text.drop_front();
    }
    if (Radix != 16 && Text.consume_front(".")) {
      IsFloat = true;
      Text = Text.drop_while(isDigit);
    }
    if (Radix != 16 && !Text.empty() && toLower(Text[0]) == 'e') {
      IsFloat = true;
      Text = Text.drop_front();
      if (!Text.empty() && (Text[0] == '+' || Text[0] == '-'))
        Text = Text.drop_front();
      if (!Text.empty() && isDigit(Text[0]))
        Report(2021,
               "expected exponent value, not '" + Text.take_front(1) + "'",
               false);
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
    Value = int32_t(V);
    NumberKind = IsFloat        ? "double constant"
                 : HasU && HasL ? "unsigned long constant"
                 : HasU         ? "unsigned int constant"
                 : HasL         ? "long constant"
                                : "int constant";
  }

  void character() {
    NumberKind = "int constant";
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
      NumberKind = "";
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
    } else if (C == '@' || C == '`' || uint8_t(C) < ' ' || C == 0x7F) {
      unknownChar();
      return next();
    } else if (C == '\\') {
      Report(2017, "illegal escape sequence", false);
      Text = Text.drop_front();
      return next();
    } else {
      if (C == '#')
        Report(2014, "preprocessor command must start as first non-whitespace",
               true);
      for (StringRef Long : {"&&", "||", "==", "!=",  "<=",  ">=", "<<", ">>",
                             "++", "--", "+=", "-=",  "*=",  "/=", "%=", "&=",
                             "|=", "^=", "->", "<<=", ">>=", "..."})
        if (Text.starts_with(Long))
          Len = std::max(Len, Long.size());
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

void Preprocessor::lineDirective(StringRef Text, std::string &Out,
                                 StringRef Breaks) {
  Source &F = file();
  Text = Text.ltrim();
  // Of the first step: that many lines were dropped.
  if (HasMarkers && Text.consume_front("+")) {
    unsigned N = 0;
    Text.consumeInteger(10, N);
    F.Line += N - 1;
    // (At the start of the script nothing is in front of the line.)
    emitLine(Out);
    return;
  }
  unsigned NextLine = F.Line;
  --F.Line;
  std::string Expanded;
  {
    SaveAndRestore Operand(InDirective, true);
    Expanded = withoutPaint(expandAlone(Text, OperandText));
  }
  auto Report = [&](unsigned Code, const Twine &T, bool IsFatal) {
    if (IsFatal)
      fatal(Code, T);
    error(Code, T);
  };
  IfExpression E(Expanded, Report);
  unsigned N = 0;
  if (!E.lineNumber(N)) {
    error(2005, "#line expected a line number, found '" +
                    (E.found().empty() ? "newline" : E.found()) + "'");
    F.Line = NextLine;
    Out += Breaks;
    return;
  }
  F.Line = N - 1;
  Text = E.rest().ltrim();
  if (!Text.empty() && Text[0] != '"') {
    E.nextToken();
    if (E.found() != "newline")
      error(2130, "#line expected a string containing the file name, found '" +
                      (E.found().empty() ? "int constant" : E.found()) + "'");
    F.Line = N;
    Out += Breaks;
    return;
  }
  if (Text.consume_front("\"")) {
    F.Name.clear();
    while (!Text.empty() && Text[0] != '"') {
      if (Text[0] == '\\' && Text.size() > 1)
        Text = Text.drop_front();
      F.Name.push_back(Text[0]);
      Text = Text.drop_front();
    }
    if (!Text.consume_front("\""))
      error(2001, "newline in constant");
    if (!Text.trim().empty())
      warning(4067, "unexpected characters following '#line' directive; "
                    "newline expected");
  }
  F.Line = N + (Breaks.empty() ? 0 : unsigned(Breaks.size()) - 1);
  emitLine(Out);
}

bool Preprocessor::evaluate(StringRef Text) {
  std::string Expanded;
  {
    SaveAndRestore Operand(InDirective, true);
    Expanded = withoutPaint(expandAlone(Text, IfText));
  }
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
    Undefined.insert(StringRef(Name).split('=').first);
  // The definitions are lines in front of the script for rc.exe; the messages
  // have no line. The predefined macros come last.
  std::vector<std::string> Defines = Opts.Defines;
  Defines.push_back("RC_INVOKED");
  Defines.push_back("_WIN32");
  for (const std::string &Define : Defines) {
    auto [Name, Value] = StringRef(Define).split('=');
    if (Undefined.contains(Name) || Name.empty() || Name[0] == '"')
      continue;
    Macro M;
    if (!StringRef(Define).contains('='))
      Value = "1";
    // The value is not read as the body of a macro, but as it is where the
    // macro is used (a comment in it is one there). What ends in a backslash is
    // nothing.
    if ((Value.size() - Value.rtrim('\\').size()) % 2)
      Value = "";
    char Quote = 0;
    for (size_t I = 0; I < Value.size(); ++I) {
      if (Value[I] == '\\')
        ++I;
      else if (Quote ? Value[I] == Quote : Value[I] == '"' || Value[I] == '\'')
        Quote = Quote ? 0 : Value[I];
    }
    if (Quote)
      Msg.error(Opts.File + "(1) : ", 2001, "newline in constant");
    std::string Body = Value.trim(" \t\v\f").str();
    std::replace(Body.begin(), Body.end(), '\t', ' ');
    if (!Body.empty())
      M.Body.push_back({MacroPiece::Text, Body, 0, false});
    addMacro(Name, std::move(M));
  }

  auto S = std::make_unique<Source>();
  S->Text = std::move(Script);
  S->IsFile = S->IsMain = true;
  S->Name = Opts.File;
  S->Dir = dirOf(Opts.File).str();
  Sources.push_back(std::move(S));
  std::string Out;
  Msg.Output = &Out;
  emitLine(Out);
  scan(Out, /*IsFinal=*/true);
  if (!Conditions.empty())
    fatal(1022, "expected '#endif'");
  Msg.Output = nullptr;
  llvm::erase(Out, '\r');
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
    Text = Preprocessor(Opts, Msg, HasMarkers).run(std::move(Text));
  outs().flush();
  Msg.Output = &Text;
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
