//===-- ResourceScriptRcParser.cpp ------------------------------*- C++-*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===---------------------------------------------------------------------===//
//
// openrt RC-MESSAGES: the parser of the rc mode (see the header). All that is
// here was observed with rc.exe 10.0.26100: which scripts it accepts, its
// messages and which text it reads on with after one.
//
//===---------------------------------------------------------------------===//

#include "ResourceScriptRcParser.h"
#include "CodePageSupport.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/ADT/StringSwitch.h"
#include "llvm/Support/SaveAndRestore.h"
#include "llvm/Support/raw_ostream.h"

#include <algorithm>
#include <cstdlib>

#ifdef _WIN32
#include "llvm/Support/Windows/WindowsSupport.h"
#endif

namespace llvm {
namespace rc {

char RcMessageError::ID = 0;

//===-- Messages ----------------------------------------------------------===//

std::pair<StringRef, unsigned> RcDiagnostics::lineOf(const char *Where) const {
  size_t Off = Where - Text.data();
  auto It = llvm::upper_bound(
      Lines, Off, [](size_t O, const SourceLine &L) { return O < L.Offset; });
  if (It == Lines.begin())
    return {File, 1};
  --It;
  StringRef Between = Text.slice(It->Offset, Off);
  unsigned Line = It->Line + unsigned(Between.count('\n')) +
                  unsigned(Between.count(SpliceBreak));
  return {It->File, Line};
}

void RcDiagnostics::print(StringRef File, unsigned Line, StringRef Kind,
                          unsigned Code, const Twine &Message) const {
  outs() << File << "(" << Line << ") : " << Kind;
  if (Code)
    outs() << " RC" << Code;
  outs() << " : " << Message << "\n";
  outs().flush();
}

void RcDiagnostics::exitWithErrors() const {
  outs().flush();
  exit(std::min(NumErrors, 255U));
}

void RcDiagnostics::error(const char *Where, unsigned Code,
                          const Twine &Message, const char *Token,
                          unsigned Kind) {
  // rc.exe stops after this many.
  if (++NumErrors > 26)
    exitWithErrors();
  auto [ErrFile, Line] = lineOf(Where);
  unsigned Id = Code ? Code : Kind;
  if (Id == LastCode && Line == LastLine)
    exitWithErrors();
  LastCode = Id;
  LastLine = Line;
  print(ErrFile, Line, "error", Code, Message);
  // Errors count for the line of the current token.
  unsigned TokenLine = Token ? lineOf(Token).second : Line;
  AtLine = TokenLine == LastTokenLine ? AtLine + 1 : 1;
  LastTokenLine = TokenLine;
  if (AtLine == 3)
    exitWithErrors();
}

void RcDiagnostics::errorAtLine0(unsigned Code, const Twine &Message) {
  ++NumErrors;
  print(File, 0, "error", Code, Message);
}

void RcDiagnostics::warning(const char *Where, unsigned Code,
                            const Twine &Message) {
  note(Where, "warning", Code, Message);
}

void RcDiagnostics::note(const char *Where, StringRef Kind, unsigned Code,
                         const Twine &Message) {
  auto [ErrFile, Line] = lineOf(Where);
  print(ErrFile, Line, Kind, Code, Message);
}

void RcDiagnostics::fatal(const char *Where, unsigned Code,
                          const Twine &Message) {
  error(Where, Code, Message);
  exitWithErrors();
}

//===-- Tokens ------------------------------------------------------------===//

RcExeParser::RcExeParser(StringRef Text, DecodeFn Decode, RcDiagnostics &Diag,
                         uint32_t LangId, bool Comments)
    : Text(Text), Decode(std::move(Decode)), Diag(Diag), Comments(Comments),
      Language(LangId) {}

// The longest string.
static constexpr size_t MaxString = 4097;

static bool isBlank(char C) {
  return (unsigned char)C <= ' ' || C == SpliceBreak;
}

// The characters that end a word or number.
static bool isDelimiter(char C) {
  return isBlank(C) || StringRef(",{}()|+-&~=\";'").contains(C);
}

// The words rc.exe knows inside statements; another one is "RC2104".
static bool isKeyword(StringRef Word) {
  static const char *const Words[] = {"ALT",
                                      "ASCII",
                                      "AUTO3STATE",
                                      "AUTOCHECKBOX",
                                      "BITMAP",
                                      "AUTORADIOBUTTON",
                                      "BLOCK",
                                      "BUTTON",
                                      "CAPTION",
                                      "CHARACTERISTICS",
                                      "CHECKBOX",
                                      "CHECKED",
                                      "CLASS",
                                      "COMBOBOX",
                                      "CONTROL",
                                      "CTEXT",
                                      "DISCARDABLE",
                                      "DEFPUSHBUTTON",
                                      "DLGINCLUDE",
                                      "DLGINIT",
                                      "EDIT",
                                      "EDITTEXT",
                                      "EXSTYLE",
                                      "FILEFLAGS",
                                      "FILEOS",
                                      "FILEFLAGSMASK",
                                      "FILESUBTYPE",
                                      "FILETYPE",
                                      "FILEVERSION",
                                      "FIXED",
                                      "FONT",
                                      "GRAYED",
                                      "GROUPBOX",
                                      "HEDIT",
                                      "HELP",
                                      "ICON",
                                      "IEDIT",
                                      "IMPURE",
                                      "INACTIVE",
                                      "LANGUAGE",
                                      "LISTBOX",
                                      "LOADONCALL",
                                      "LTEXT",
                                      "MENU",
                                      "MENUBARBREAK",
                                      "MENUBREAK",
                                      "MENUITEM",
                                      "MOVEABLE",
                                      "NOINVERT",
                                      "NONSHARED",
                                      "NOT",
                                      "OWNERDRAW",
                                      "POPUP",
                                      "PRELOAD",
                                      "PRODUCTVERSION",
                                      "PURE",
                                      "PUSHBOX",
                                      "PUSHBUTTON",
                                      "RADIOBUTTON",
                                      "RCDATA",
                                      "RTEXT",
                                      "SCROLLBAR",
                                      "SEPARATOR",
                                      "SHARED",
                                      "SHIFT",
                                      "STATE3",
                                      "STATIC",
                                      "STYLE",
                                      "USERBUTTON",
                                      "VALUE",
                                      "VERSION",
                                      "VIRTKEY"};
  return llvm::any_of(
      Words, [&](const char *W) { return Word.equals_insensitive(W); });
}

void RcExeParser::skipSpace() {
  while (Pos < Text.size()) {
    if (isBlank(Text[Pos])) {
      ++Pos;
    } else if (Text[Pos] == ';' ||
               (Comments && Text.substr(Pos).starts_with("//"))) {
      // A semicolon starts a comment. The others are gone here (or are none,
      // where the preprocessor took them for part of a string).
      Pos = std::min(Text.find('\n', Pos), Text.size());
    } else if (Comments && Text.substr(Pos).starts_with("/*")) {
      size_t End = Text.find("*/", Pos + 2);
      Pos = End == StringRef::npos ? Text.size() : End + 2;
    } else {
      return;
    }
  }
}

RcExeParser::Token RcExeParser::lex() {
  skipSpace();
  Token T;
  if (Pos >= Text.size()) {
    T.Text = Text.substr(Text.size());
    return T;
  }
  size_t Start = Pos;
  char C = Text[Pos];
  char Next = Pos + 1 < Text.size() ? Text[Pos + 1] : 0;

  if (C == '"' || ((C == 'L' || C == 'l') && Next == '"')) {
    // Up to a quote that is not doubled; over lines too.
    Pos = Text.find('"', Start + (C == '"' ? 1 : 2));
    while (Pos != StringRef::npos && Text.substr(Pos + 1).starts_with("\""))
      Pos = Text.find('"', Pos + 2);
    if (Pos == StringRef::npos)
      Diag.fatal(Text.end(), 2103, "unexpected end of file in string literal");
    ++Pos;
    T.Kind = TkString;
    T.Text = Text.slice(Start, Pos);
    StringRef Inner = T.Text.drop_front(C == '"' ? 1 : 2).drop_back(1);
    // As rc.exe shows it in messages: with its escapes ("\\a" is 8), and a
    // doubled quote one.
    LastText.clear();
    bool IsWide = C != '"';
    auto Digits = [&](size_t &I, unsigned Base, size_t Max) {
      unsigned V = 0;
      size_t N = 0;
      for (; N < Max && I < Inner.size(); ++N, ++I) {
        char D = Inner[I];
        unsigned X = isDigit(D) ? D - '0' : isHexDigit(D) ? (D | 0x20) - 'a' + 10 : 99;
        if (X >= Base)
          break;
        V = V * Base + X;
      }
      return std::make_pair(V, N);
    };
    for (size_t I = 0; I < Inner.size();) {
      char Ch = Inner[I];
      if (Ch == '"' && I + 1 < Inner.size() && Inner[I + 1] == '"') {
        LastText += '"';
        I += 2;
        continue;
      }
      if (Ch != '\\' || I + 1 == Inner.size()) {
        LastText += Ch;
        ++I;
        continue;
      }
      char E = Inner[I + 1];
      I += 2;
      switch (E) {
      case '\\': LastText += '\\'; break;
      case '"': LastText += '"'; break;
      case 'n': LastText += '\n'; break;
      case 't': LastText += '\t'; break;
      case 'r': LastText += '\r'; break;
      case 'a': LastText += '\b'; break;
      case 'x': case 'X': {
        auto [V, N] = Digits(I, 16, IsWide ? 4 : 2);
        if (N)
          LastText += char(V);
        else
          LastText += std::string("\\") + E;
        break;
      }
      default:
        if (E >= '0' && E <= '7') {
          --I;
          auto [V, N] = Digits(I, 8, 3);
          LastText += char(V);
        } else {
          LastText += '\\';
          LastText += E;
        }
      }
    }
    if (Inner.size() > MaxString / 2) {
      // A doubled quote counts one, a line break two.
      SmallVector<UTF16, 0> Units;
      utf8ToUtf16(Inner, Units);
      size_t Length = Units.size();
      for (size_t I = 0; I < Inner.size(); ++I) {
        if (Inner[I] == '"') {
          --Length;
          ++I;
        } else if (Inner[I] == '\n') {
          ++Length;
        } else if (Inner[I] == SpliceBreak) {
          Length -= 2;
        }
      }
      if (Length > MaxString)
        Diag.fatal(T.Text.data() + T.Text.size(), 2102,
                   "string literal too long");
    }
    return T;
  }

  size_t DigitLength;
  if (rcDigit(Text.substr(Pos), DigitLength) >= 0) {
    // The digits, L for a long value; the rest up to a delimiter is ignored
    // ("5.6" is 5, "10x" is 10).
    unsigned Radix = 10;
    if (C == '0' && (Next == 'x' || Next == 'X'))
      Radix = 16, Pos += 2;
    else if (C == '0' && Next == 'o')
      Radix = 8, Pos += 2;
    uint32_t V = 0;
    if (Radix == 10) {
      for (int D; (D = rcDigit(Text.substr(Pos), DigitLength)) >= 0;
           Pos += DigitLength)
        V = V * 10 + uint32_t(D);
    }
    while (Radix != 10 && Pos < Text.size() && hexDigitValue(Text[Pos]) < Radix)
      V = V * Radix + hexDigitValue(Text[Pos++]);
    bool Long = Pos < Text.size() && (Text[Pos] == 'L' || Text[Pos] == 'l');
    while (Pos < Text.size() && !isDelimiter(Text[Pos]))
      ++Pos;
    T.Kind = TkInt;
    T.Text = Text.slice(Start, Pos);
    T.Value = RCInt(V, Long);
    LastText = T.Text.str();
    return T;
  }

  ++Pos;
  if (isDelimiter(C) && C != '\'') {
    T.Text = Text.slice(Start, Pos);
    T.Kind = C == '{' ? TkBegin : C == '}' ? TkEnd : TkPunct;
    return T;
  }

  while (Pos < Text.size() && !isDelimiter(Text[Pos]))
    ++Pos;
  T.Text = Text.slice(Start, Pos);
  LastText = T.Text.str();
  if (T.Text.equals_insensitive("BEGIN"))
    T.Kind = TkBegin;
  else if (T.Text.equals_insensitive("END"))
    T.Kind = TkEnd;
  else
    T.Kind = TkWord;
  return T;
}

const RcExeParser::Token &RcExeParser::peek() {
  if (!HaveToken) {
    Current = lex();
    HaveToken = true;
    if (CheckWords && Current.Kind == TkWord && !isKeyword(Current.Text)) {
      // A comment right after the word is read with it.
      const char *Where = Current.Text.data();
      if (Pos < Text.size() && Text[Pos] == ';')
        Where = Text.data() + std::min(Text.find('\n', Pos) + 1, Text.size());
      Diag.fatal(Where, 2104, "undefined keyword or key name: " + Current.Text);
    }
  }
  return Current;
}

RcExeParser::Token RcExeParser::take() {
  Token T = peek();
  HaveToken = false;
  return T;
}

void RcExeParser::skipParens(StringRef Chars) {
  while (peek().Kind == TkPunct && Chars.contains(Current.Text[0]))
    drop();
}

bool RcExeParser::skipComma() {
  if (!isPunct(','))
    return false;
  drop();
  return true;
}

void RcExeParser::toRaw() {
  if (HaveToken) {
    Pos = Current.Text.data() - Text.data();
    HaveToken = false;
  }
}

void RcExeParser::checkWords(bool Check) {
  // A token that was read ahead is read again.
  toRaw();
  CheckWords = Check;
}

bool RcExeParser::rawEof() {
  toRaw();
  skipSpace();
  return Pos >= Text.size();
}

// A name or type: all up to a blank.
StringRef RcExeParser::rawToken() {
  size_t Start = Pos;
  while (Pos < Text.size() && !isBlank(Text[Pos]))
    ++Pos;
  LastText = Text.slice(Start, Pos).str();
  return Text.slice(Start, Pos);
}

StringRef RcExeParser::rawWord() {
  size_t Start = Pos;
  while (Pos < Text.size() && !isDelimiter(Text[Pos]))
    ++Pos;
  if (Start != Pos)
    LastText = Text.slice(Start, Pos).str();
  return Text.slice(Start, Pos);
}

//===-- Expressions -------------------------------------------------------===//

bool RcExeParser::isNumberStart() {
  return peek().Kind == TkInt || isPunct('-') || isPunct('~') || isPunct('(') ||
         isPunct(')') || (AllowNot && isWord("NOT"));
}

bool RcExeParser::parseExpr(RCInt &Value) {
  const char *Start = here();
  // Parentheses in front are skipped; alone they are 0.
  bool IsClosed = isPunct(')');
  skipParens(")");
  if (AllowSign && isPunct('+')) {
    // After a sign parentheses need not match (and NOT is none).
    SaveAndRestore Loose(LooseParens, true);
    SaveAndRestore NoNot(AllowNot, false);
    drop();
    Value = parseExprRest(parseOperand(Start, 0), Start, 0).getValue();
    return true;
  }
  if (!isNumberStart()) {
    if (IsClosed)
      Value = parseExprRest(RCInt(0), Start, 0).getValue();
    return IsClosed;
  }
  Value = parseExprRest(parseTerm(Start, 0), Start, 0).getValue();
  return true;
}

// Another text than a string. What is in parentheses is read as a number.
void RcExeParser::noString(unsigned Code, const Twine &Message, bool Skip) {
  RCInt V = 0;
  if (isPunct('(') && parseExpr(V)) {
    // (The next token is not read yet.)
    const char *Where = Text.data() + Pos;
    Diag.error(Where, Code, Message, Where);
    return;
  }
  error(Code, Message);
  if (Skip)
    drop();
}

static void applyOperator(char Op, IntWithNotMask &Value,
                          const IntWithNotMask &Rhs) {
  switch (Op) {
  case '+':
    Value += Rhs;
    break;
  case '-':
    Value -= Rhs;
    break;
  case '|':
    Value |= Rhs;
    break;
  case '&':
    Value &= Rhs;
    break;
  }
}

// Whether one of the characters is next.
bool RcExeParser::isNext(StringRef Chars) {
  if (HaveToken)
    return Current.Kind == TkPunct && Chars.contains(Current.Text[0]);
  skipSpace();
  return Pos < Text.size() && Chars.contains(Text[Pos]);
}

bool RcExeParser::isOperator() {
  return isPunct('+') || isPunct('-') || isPunct('|') || isPunct('&');
}

IntWithNotMask RcExeParser::parseExprRest(IntWithNotMask Value,
                                          const char *Start, unsigned Depth) {
  while (true) {
    if (Depth == 0 && isNext(")") && isPunct(')')) {
      drop();
      if (!LooseParens)
        Diag.error(Start, 1013, "mismatched parentheses");
      continue;
    }
    // (Another text is no token yet.)
    if (!isNext("+-|&") || !isOperator())
      return Value;
    char Op = take().Text[0];
    applyOperator(Op, Value, parseOperand(Start, Depth));
  }
}

IntWithNotMask RcExeParser::parseTerm(const char *Start, unsigned Depth) {
  Token T = take();
  if (T.Kind == TkInt) {
    LastNumber = T.Text.str();
    return T.Value;
  }
  if (T.Kind == TkWord) // NOT
    return IntWithNotMask(RCInt(0), parseOperand(Start, Depth).getValue());
  switch (T.Text[0]) {
  case '-':
  case '~': {
    // Only a number right after the sign belongs to it; another word there is
    // 0.
    RCInt V = 0;
    if (Pos < Text.size() && isDigitAt(Pos)) {
      Token Number = take();
      V = Number.Value;
      LastNumber = (T.Text + Number.Text).str();
    } else {
      size_t Start = Pos;
      while (Pos < Text.size() && !isDelimiter(Text[Pos]))
        ++Pos;
      if (Pos != Start)
        LastNumber = (T.Text + Text.slice(Start, Pos)).str();
    }
    return T.Text[0] == '-' ? -V : ~V;
  }
  case '(': {
    IntWithNotMask V = parseOperand(Start, Depth + 1);
    V = parseExprRest(V, Start, Depth + 1);
    if (isNext(")") && isPunct(')'))
      drop();
    else if (!LooseParens)
      Diag.error(Start, 1013, "mismatched parentheses");
    return V;
  }
  default: // A lone ")".
    return RCInt(0);
  }
}

// The operand after an operator or "(". Another text than a number is skipped
// with an error; it is no token then (a string is taken only up to a blank or
// its end).
IntWithNotMask RcExeParser::parseOperand(const char *Start, unsigned Depth) {
  // (rc.exe crashes somewhere.)
  SaveAndRestore Nested(NestingDepth, NestingDepth + 1);
  checkNesting();
  skipSpace();
  if (AllowNot && Text.substr(Pos).starts_with_insensitive("not") &&
      (Pos + 3 >= Text.size() || isDelimiter(Text[Pos + 3])))
    return parseTerm(Start, Depth);
  if (Pos < Text.size() &&
      (isDigitAt(Pos) || StringRef("-~(").contains(Text[Pos])))
    return parseTerm(Start, Depth);
  if (LooseParens && Depth && Pos < Text.size() && Text[Pos] == '+') {
    ++Pos;
    return parseOperand(Start, Depth);
  }
  size_t Begin = Pos;
  if (Pos < Text.size() && Text[Pos] == '"')
    ++Pos;
  while (Pos < Text.size() && !isDelimiter(Text[Pos]))
    ++Pos;
  if (Begin != Pos)
    LastText = Text.slice(Begin, Pos).str();
  else if (Pos < Text.size())
    ++Pos;
  Diag.error(Start, 2237, "numeric value expected at " + Twine(LastText));
  return RCInt(0);
}

// A style: numbers with NOT; parentheses are ignored, but after a sign.
bool RcExeParser::parseStyleExpr(IntWithNotMask &Value) {
  bool Any = false, Not = false;
  char Op = '|';
  auto IsSignedParen = [&]() {
    return (isPunct('-') || isPunct('~')) && Pos < Text.size() &&
           !isDigitAt(Pos);
  };
  while (true) {
    if (isPunct('(') || isPunct(')')) {
      drop();
      Any = true;
      continue;
    }
    if (isWord("NOT")) {
      drop();
      Not = true;
      Any = true;
      continue;
    }
    if (isPunct('+') && Op == '|' && !Not) { // In front of it.
      drop();
      Op = '+';
      Any = true;
      continue;
    }
    if (!isNumberStart() || (!Any && IsSignedParen())) {
      if (!Any)
        return false;
      error(2237, "numeric value expected at " + Twine(LastText));
      if (Not)
        drop();
      return true;
    }
    Any = true;
    IntWithNotMask V;
    const char *Start = here();
    if (IsSignedParen()) {
      char Sign = take().Text[0];
      V = RCInt(0);
      if (isPunct('('))
        V = parseTerm(Start, 0).getValue();
      V = Sign == '-' ? -V.getValue() : ~V.getValue();
    } else {
      V = parseTerm(Start, 0);
    }
    if (Not)
      Value |= IntWithNotMask(RCInt(0), V.getValue());
    else
      applyOperator(Op, Value, V);
    Not = false;
    while (isPunct('(') || isPunct(')'))
      drop();
    if (!isOperator())
      return true;
    Op = take().Text[0];
  }
}

uint32_t RcExeParser::parseNumber(unsigned Code, const Twine &Message,
                                  bool IsLoose) {
  RCInt V = 0;
  SaveAndRestore Loose(LooseParens, IsLoose);
  if (!parseExpr(V))
    error(Code, Message);
  return V;
}

//===-- Common statements -------------------------------------------------===//

std::unique_ptr<RCResource> RcExeParser::parseLanguage(bool &Ok) {
  Ok = false;
  checkWords(false);
  RCInt Lang = 0, Sub = 0;
  if (!parseExpr(Lang)) {
    error(2144, "PRIMARY LANGUAGE ID not a number");
    drop();
    return nullptr;
  }
  if (!skipComma()) {
    error(2146, "missing comma in LANGUAGE statement");
    drop();
    return nullptr;
  }
  if (!parseExpr(Sub)) {
    error(2147, "SUBLANGUAGE ID not a number");
    drop();
    return nullptr;
  }
  Ok = true;
  return std::make_unique<LanguageResource>(Lang, Sub);
}

// VERSION, CHARACTERISTICS and LANGUAGE. False when there is none of them.
bool RcExeParser::parseCommonStmt(OptionalStmtList &Stmts) {
  bool OldCheck = CheckWords;
  if (isWord("LANGUAGE")) {
    drop();
    bool Ok;
    if (auto Stmt = parseLanguage(Ok)) {
      auto *L = static_cast<LanguageResource *>(Stmt.get());
      BlockLanguage = uint16_t(L->Lang | (L->SubLang << 10));
      Stmts.addStmt(std::unique_ptr<OptionalStmt>(
          static_cast<OptionalStmt *>(Stmt.release())));
    }
    checkWords(OldCheck);
    return true;
  }
  bool IsVersion = isWord("VERSION");
  if (!IsVersion && !isWord("CHARACTERISTICS"))
    return false;
  drop();
  checkWords(false);
  RCInt V = 0;
  if (!parseExpr(V)) {
    error(IsVersion ? 2139 : 2140,
          Twine(IsVersion ? "VERSION" : "CHARACTERISTICS") + " not a number");
    drop();
  } else if (IsVersion) {
    Stmts.addStmt(std::make_unique<VersionStmt>(V));
  } else {
    Stmts.addStmt(std::make_unique<CharacteristicsStmt>(V));
  }
  checkWords(OldCheck);
  return true;
}

// The statements before the block, and its BEGIN.
OptionalStmtList RcExeParser::parseStmtsToBegin(unsigned Code,
                                                const Twine &Message) {
  OptionalStmtList Stmts;
  checkWords(false);
  while (peek().Kind != TkBegin) {
    if (parseCommonStmt(Stmts))
      continue;
    error(Code, Message);
    drop();
  }
  drop();
  return Stmts;
}

uint16_t RcExeParser::parseRawFlags(uint16_t Flags) {
  while (!rawEof()) {
    size_t Start = Pos;
    StringRef Word = rawWord();
    if (Word.equals_insensitive("PRELOAD"))
      Flags |= MfPreload;
    else if (Word.equals_insensitive("LOADONCALL"))
      Flags &= ~MfPreload;
    else if (Word.equals_insensitive("FIXED"))
      Flags &= ~(MfMoveable | MfDiscardable);
    else if (Word.equals_insensitive("MOVEABLE"))
      Flags |= MfMoveable;
    else if (Word.equals_insensitive("DISCARDABLE"))
      Flags |= MfDiscardable | MfMoveable | MfPure;
    else if (Word.equals_insensitive("PURE") ||
             Word.equals_insensitive("SHARED"))
      Flags |= MfPure;
    else if (Word.equals_insensitive("IMPURE") ||
             Word.equals_insensitive("NONSHARED"))
      Flags &= ~(MfPure | MfDiscardable);
    else {
      Pos = Start;
      break;
    }
  }
  return Flags;
}

// A name or type: a number (its low 16 bits, unless they are 0), or text. Of a
// hexadecimal number the first four digits are read, whatever comes after them.
IntOrString RcExeParser::nameOf(StringRef Raw) {
  StringRef Digits = Raw;
  uint32_t V = 0;
  if (Digits.consume_front_insensitive("0x")) {
    Digits = Digits.take_front(4).take_while(isHexDigit);
    if (!Digits.empty())
      (void)Digits.getAsInteger(16, V);
  } else {
    size_t Length;
    for (int D; (D = rcDigit(Digits, Length)) >= 0;
         Digits = Digits.drop_front(Length))
      V = V * 10 + uint32_t(D);
    V = Digits.empty() ? V & 0xFFFF : 0;
  }
  return V ? IntOrString(V) : IntOrString(Raw);
}

//===-- Statements --------------------------------------------------------===//

std::unique_ptr<RCResource> RcExeParser::next(const char *&Where) {
  while (true) {
    checkWords(false);
    if (rawEof())
      return nullptr;
    Where = Text.data() + Pos;
    StringRef Name = rawToken();

    if (Name.equals_insensitive("LANGUAGE")) {
      bool Ok;
      auto Stmt = parseLanguage(Ok);
      if (!Ok)
        continue;
      auto *L = static_cast<LanguageResource *>(Stmt.get());
      Language = uint16_t(L->Lang | (L->SubLang << 10));
      toRaw();
      return Stmt;
    }
    if (Name.equals_insensitive("STRINGTABLE")) {
      if (auto Res = parseStringTable())
        return Res;
      continue;
    }
    if (Name.equals_insensitive("VERSION") ||
        Name.equals_insensitive("CHARACTERISTICS")) {
      bool IsVersion = Name.equals_insensitive("VERSION");
      RCInt V = 0;
      if (!parseExpr(V)) {
        error(IsVersion ? 2139 : 2140,
              Twine(IsVersion ? "VERSION" : "CHARACTERISTICS") +
                  " not a number");
        drop();
        continue;
      }
      toRaw();
      if (IsVersion)
        return std::make_unique<VersionStmt>(V);
      return std::make_unique<CharacteristicsStmt>(V);
    }

    if (rawEof())
      return nullptr;
    StringRef TypeName = rawToken();
    IntOrString Type = nameOf(TypeName);

    unsigned Num = Type.isInt() ? unsigned(Type.getInt())
                                : StringSwitch<unsigned>(TypeName.upper())
                                      .Case("CURSOR", 12)
                                      .Case("BITMAP", 2)
                                      .Case("ICON", 14)
                                      .Case("MENU", 4)
                                      .Case("DIALOG", 5)
                                      .Case("FONTDIR", 7)
                                      .Case("ACCELERATORS", 9)
                                      .Case("RCDATA", 10)
                                      .Case("MESSAGETABLE", 11)
                                      .Case("VERSIONINFO", 16)
                                      .Case("DLGINCLUDE", 17)
                                      .Case("PLUGPLAY", 19)
                                      .Case("VXD", 20)
                                      .Case("ANICURSOR", 21)
                                      .Case("ANIICON", 22)
                                      .Case("HTML", 23)
                                      .Case("DLGINIT", 240)
                                      .Case("TOOLBAR", 241)
                                      .Case("DIALOGEX", 0x10005)
                                      .Case("MENUEX", 0x10004)
                                      .Case("STRINGTABLE", 0x10006)
                                      .Case("FONT", 8)
                                      .Default(0);

    std::unique_ptr<RCResource> Res;
    switch (Num) {
    case 4:
      Res = parseMenu();
      break;
    case 0x10004:
      Res = parseMenuEx();
      break;
    case 5:
    case 0x10005:
      Res = parseDialog(Num != 5);
      break;
    case 9:
      Res = parseAccelerators();
      break;
    case 16:
      Res = parseVersionInfo();
      break;
    case 17:
      Res = parseDlgInclude();
      break;
    case 241:
      Res = parseToolbar();
      break;
    case 0x10006:
      Diag.errorAtLine0(2255, "named STRINGTABLEs are not allowed");
      Res = parseStringTable();
      break;
    case 1:
    case 2:
    case 3:
    case 7:
    case 8:
    case 11:
    case 12:
    case 14:
    case 21:
    case 22:
      Res =
          parseFile(TypeName, Num > 0xFFFF ? Type : IntOrString(uint32_t(Num)),
                    /*AllowBlock=*/false, Where);
      break;
    default:
      Res = parseFile(TypeName, Num ? IntOrString(uint32_t(Num)) : Type,
                      /*AllowBlock=*/true, Where);
      break;
    }
    toRaw();
    if (!Res)
      continue;
    if (Num != 0x10006)
      Res->setName(nameOf(Name));
    if (Num == 8) { // FONT
      if (!Res->ResName.isInt()) {
        Diag.error(Where, 2143, "font names must be ordinals");
        continue;
      }
      uint32_t ID = Res->ResName.getInt();
      if (!FontIDs.insert(ID).second) {
        // Not counted as an error; the font is dropped.
        Diag.note(Where, "error", 2181, "duplicate font ID " + Twine(ID));
        continue;
      }
    }
    return Res;
  }
}

static std::unique_ptr<RCResource>
makeFileResource(IntOrString Type, StringRef File, uint16_t Flags) {
  if (Type.isInt())
    switch (uint32_t(Type.getInt())) {
    case RkBitmap:
      return std::make_unique<BitmapResource>(File, Flags);
    case RkCursorGroup:
      return std::make_unique<CursorResource>(File, Flags);
    case RkIconGroup:
      return std::make_unique<IconResource>(File, Flags);
    case RkHTML:
      return std::make_unique<HTMLResource>(File, Flags);
    default:
      break;
    }
  return std::make_unique<UserDefinedResource>(Type, File, Flags);
}

std::unique_ptr<RCResource> RcExeParser::parseFile(StringRef TypeName,
                                                   IntOrString Type,
                                                   bool AllowBlock,
                                                   const char *&Where) {
  bool IsIcon = Type.isInt() && (Type.getInt() == RkCursorGroup ||
                                 Type.getInt() == RkIconGroup);
  uint16_t Flags = parseRawFlags(
      Type.isInt() && Type.getInt() == 8 ? MfMoveable | MfPure | MfDiscardable
      : IsIcon ? IconResource::getDefaultMemoryFlags()
               : UserDefinedResource::getDefaultMemoryFlags());
  if (rawEof()) {
    Diag.error(Text.end(), 2135, "file not found: " + Twine(TypeName.upper()),
               Text.end());
    return nullptr;
  }
  Where = Text.data() + Pos;
  char C = Text[Pos];
  bool IsLong =
      (C == 'L' || C == 'l') && Text.substr(Pos + 1).starts_with("\"");
  if (C == '"' || IsLong) {
    // The name with its escapes, up to a null character.
    std::string Name;
    utf16ToUtf8(Decode(take().Text), Name);
    return makeFileResource(Type, Saver.save("\"" + Twine(Name) + "\""), Flags);
  }
  bool IsSigned =
      (C == '-' || C == '~') && Pos + 1 < Text.size() && isDigitAt(Pos + 1);
  if (isDigitAt(Pos) || IsSigned) {
    // Read as a number: the name is its last part.
    RCInt V = 0;
    (void)parseExpr(V);
    return makeFileResource(Type, Saver.save(LastNumber), Flags);
  }
  if (C == '(') {
    // Also a number; a string in it is none.
    unsigned Before = Diag.errors();
    RCInt V = 0;
    (void)parseExpr(V);
    if (Diag.errors() != Before) {
      Diag.error(Where, 2135, "file not found: " + Twine(LastText), Where);
      return nullptr;
    }
    return makeFileResource(Type, Saver.save(LastNumber), Flags);
  }
  StringRef Word = rawWord();
  if (Word.empty()) {
    if (C == '{' && AllowBlock)
      ++Pos;
    else {
      Diag.error(Where, 2135, "file not found: " + Twine(TypeName.upper()),
                 Where);
      ++Pos;
      return nullptr;
    }
  } else if (!AllowBlock || !Word.equals_insensitive("BEGIN")) {
    return makeFileResource(Type, Word, Flags);
  }

  std::vector<IntOrString> Data;
  if (!parseData(Data))
    return nullptr;
  return std::make_unique<UserDefinedResource>(Type, std::move(Data), Flags);
}

// Data up to END.
bool RcExeParser::parseData(std::vector<IntOrString> &Data) {
  SaveAndRestore NoSign(AllowSign, false);
  checkWords(true);
  while (peek().Kind != TkEnd) {
    RCInt V = 0;
    if (isPunct(')')) { // Nothing.
      drop();
      if (Data.empty())
        continue;
    } else if (peek().Kind == TkString) {
      Data.push_back(take().Text);
    } else if (parseExpr(V)) {
      Data.push_back(V.isLong() ? V : RCInt(uint32_t(V) & 0xFFFF));
    } else {
      error(2164, "unexpected value in RCDATA");
      drop();
      return false;
    }
    while (skipComma()) {
    }
  }
  drop();
  return true;
}

std::unique_ptr<RCResource> RcExeParser::parseDlgInclude() {
  uint16_t Flags = parseRawFlags(RCResource::getDefaultMemoryFlags());
  checkWords(false);
  skipParens(")");
  if (peek().Kind != TkString) {
    noString(2165, "string not found in DLGINCLUDE statement");
    return nullptr;
  }
  // The text, with a null character.
  StringRef Str = take().Text;
  if (Str[0] != '"')
    Str = Str.drop_front(1);
  std::vector<IntOrString> Data{IntOrString(Str), IntOrString("\"\\0\"")};
  return std::make_unique<UserDefinedResource>(IntOrString(17U),
                                               std::move(Data), Flags);
}

//===-- STRINGTABLE -------------------------------------------------------===//

std::unique_ptr<RCResource> RcExeParser::parseStringTable() {
  uint16_t Flags = parseRawFlags(StringTableResource::getDefaultMemoryFlags());
  BlockLanguage = Language;
  OptionalStmtList Stmts =
      parseStmtsToBegin(2105, "BEGIN expected in string table");
  uint32_t TableLanguage = BlockLanguage;
  auto Table = std::make_unique<StringTableResource>(std::move(Stmts), Flags);

  checkWords(true);
  bool First = true;
  while (First || peek().Kind != TkEnd) {
    // An empty table is an error too.
    First = false;
    RCInt ID = 0;
    if (!parseExpr(ID)) {
      error(2148, "expected numeric constant in string table");
      error(2110, "expected numerical string id");
    }
    // The string may be in parentheses (which need not match).
    skipParens("()");
    if (skipComma())
      skipParens("()");
    Token Str = peek();
    std::vector<StringRef> Parts;
    std::string Shown;
    if (Str.Kind == TkString) {
      drop();
      Parts.push_back(Str.Text);
    } else {
      error(2150, "expected string in STRINGTABLE");
      drop();
      Shown = Str.Text.str();
    }
    // More strings on the same line belong to it.
    while (true) {
      StringRef Rest = Text.substr(Pos);
      Rest = Rest.drop_while([](char C) { return C != '\n' && isBlank(C); });
      if (!HaveToken &&
          (Rest.starts_with("\"") || Rest.starts_with_insensitive("L\"")))
        Parts.push_back(take().Text);
      else if (!isNext(")") || !isPunct(')'))
        break;
      else
        drop();
    }
    if (Str.Kind == TkString)
      for (StringRef Part : Parts)
        for (UTF16 C : Decode(Part))
          Shown += C <= 0xFF ? std::string(1, char(C)) : std::string(1, '\x01');
    // The text is shown up to a null character.
    Shown = Shown.substr(0, Shown.find('\0'));
    auto [It, New] = Strings.insert({{TableLanguage, uint16_t(ID)}, Shown});
    if (!New) {
      unsigned N = uint16_t(ID);
      std::string Id = std::to_string(N) + "(0x" + utohexstr(N, true) + ")";
      std::string Message = "cannot reuse string constants, " + Id + " - \"" +
                            It->second + "\" already defined. Cannot add " +
                            Id + " - \"" + Shown + "\".";
      // rc.exe shows nothing from a character past 255 on.
      Message.resize(std::min(Message.size(), Message.find('\x01')));
      Diag.error(Str.Text.data(), 2151, Message, here());
      continue;
    }
    if (!Parts.empty())
      Table->addStrings(uint16_t(ID), std::move(Parts));
  }
  drop();
  return Table;
}

//===-- ACCELERATORS ------------------------------------------------------===//

static bool isKeyAlnum(UTF16 C) {
  if (C < 0x80)
    return isAlnum(char(C));
#ifdef _WIN32
  return IsCharAlphaNumericW(wchar_t(C));
#else
  return C >= 0xC0 && C != 0xD7 && C != 0xF7;
#endif
}

uint16_t acceleratorKey(ArrayRef<UTF16> Key, bool IsVirtKey) {
  if (Key.empty() || Key.size() > 2)
    return 0;
  if (Key.size() == 2 && Key[0] == '^') {
    if (Key[1] == '^')
      return '^';
    return Key[1] < 0x80 && isAlpha(char(Key[1])) ? toUpper(char(Key[1])) - '@'
                                                  : 0;
  }
  // (rc.exe adds them: L"\xD83D\xDE00" is 0x1B00.)
  if (Key.size() == 2)
    return uint16_t((uint32_t(Key[0]) << 8) + Key[1]);
  if (Key[0] == '^')
    return 0;
  return IsVirtKey && Key[0] < 0x80 ? toUpper(char(Key[0])) : Key[0];
}

void RcExeParser::checkAccelerator(const Token &Key) {
  std::vector<UTF16> Chars = Decode(Key.Text);
  auto Error = [&](unsigned Code, const Twine &Message) {
    Diag.error(Key.Text.data(), Code, Message);
  };
  if (Chars.empty())
    return Error(2155, "invalid accelerator");
  if (Chars[0] == '^') {
    if (Chars.size() == 2 && Chars[1] == '^')
      return;
    if (Chars.size() != 2)
      Error(2152, "invalid control character");
    if (Chars.size() < 2 || Chars[1] >= 0x80 || !isAlpha(char(Chars[1])))
      if (Chars.size() <= 2)
        Error(2154, "control character out of range [^A - ^Z]");
    return;
  }
  if (Chars.size() > 2)
    Error(2155, "invalid accelerator");
}

std::unique_ptr<RCResource> RcExeParser::parseAccelerators() {
  using Accelerator = AcceleratorsResource::Accelerator;
  uint16_t Flags = parseRawFlags(AcceleratorsResource::getDefaultMemoryFlags());
  OptionalStmtList Stmts =
      parseStmtsToBegin(2106, "BEGIN expected in accelerator table");
  auto Res = std::make_unique<AcceleratorsResource>(std::move(Stmts), Flags);

  checkWords(true);
  while (peek().Kind != TkEnd) {
    IntOrString Event;
    skipParens(")");
    bool IsString = peek().Kind == TkString;
    RCInt Value = 0;
    Token Key;
    if (IsString) {
      Key = take();
      Event = Key.Text;
      checkAccelerator(Key);
      skipParens(")");
    } else if (parseExpr(Value)) {
      Event = RCInt(uint32_t(Value) & 0xFFFF);
    } else {
      error(2156, "expected string or constant accelerator command");
      drop();
      // Like a string with no key.
      IsString = true;
    }
    if (!skipComma()) {
      error(2157, "expected comma in accelerator table");
      drop();
    }
    RCInt ID = 0;
    if (!parseExpr(ID)) {
      error(2107, "expected numeric command value");
      error(2107, "expected numeric command value");
    }
    uint16_t Options = 0;
    while (skipComma()) {
      unsigned Option = StringSwitch<unsigned>(peek().Text.upper())
                            .Case("ASCII", Accelerator::ASCII)
                            .Case("VIRTKEY", Accelerator::VIRTKEY)
                            .Case("NOINVERT", Accelerator::NOINVERT)
                            .Case("ALT", Accelerator::ALT)
                            .Case("SHIFT", Accelerator::SHIFT)
                            .Case("CONTROL", Accelerator::CONTROL)
                            .Default(0);
      if (Option) {
        Options |= Option;
      } else {
        error(2159, "invalid accelerator type [ASCII or VIRTKEY]");
        drop();
        break;
      }
      drop();
    }
    bool IsVirtKey = Options & Accelerator::VIRTKEY;
    if (!IsString && !IsVirtKey && !(Options & Accelerator::ASCII))
      error(2163, "accelerator type required [ASCII or VIRTKEY]");
    if (IsVirtKey) {
      if (IsString && !Key.Text.empty() &&
          !isKeyAlnum(acceleratorKey(Decode(Key.Text), true)))
        Diag.warning(here(), 4204,
                     "ASCII character not equivalent to virtual key code");
    } else if (Options & (Accelerator::SHIFT | Accelerator::CONTROL)) {
      Diag.warning(here(), 4203, "SHIFT or CONTROL used without VIRTKEY");
    }
    if (IsString && Key.Text.empty())
      continue;
    Res->addAccelerator(Event, uint32_t(ID) & 0xFFFF, Options);
  }
  drop();
  return Res;
}

//===-- MENU and MENUEX ---------------------------------------------------===//

// The flags after a menu item, with or without commas.
static unsigned menuFlag(StringRef Word) {
  return StringSwitch<unsigned>(Word.upper())
      .Case("CHECKED", MenuDefinition::CHECKED)
      .Case("GRAYED", MenuDefinition::GRAYED)
      .Case("HELP", MenuDefinition::HELP)
      .Case("INACTIVE", MenuDefinition::INACTIVE)
      .Case("MENUBARBREAK", MenuDefinition::MENUBARBREAK)
      .Case("MENUBREAK", MenuDefinition::MENUBREAK)
      .Case("BITMAP", 0x0004)
      .Case("OWNERDRAW", 0x0100)
      .Default(0);
}

std::unique_ptr<RCResource> RcExeParser::parseMenu() {
  uint16_t Flags = parseRawFlags(RCResource::getDefaultMemoryFlags());
  OptionalStmtList Stmts = parseStmtsToBegin(2121, "BEGIN expected in menu");
  MenuDefinitionList Items;
  checkWords(true);
  SaveAndRestore SignInNumbers(AllowSign, true);
  parseMenuItems(Items);
  return std::make_unique<MenuResource>(std::move(Stmts), std::move(Items),
                                        Flags);
}

void RcExeParser::parseMenuItems(MenuDefinitionList &List) {
  SaveAndRestore Nested(NestingDepth, NestingDepth + 1);
  checkNesting();
  if (peek().Kind == TkEnd)
    error(2124, "empty menus not allowed");
  auto ParseFlags = [&]() {
    uint16_t Flags = 0;
    while (true) {
      skipComma();
      skipParens(")");
      unsigned Flag = peek().Kind == TkWord ? menuFlag(peek().Text) : 0;
      if (!Flag)
        return Flags;
      Flags |= Flag;
      drop();
    }
  };
  while (peek().Kind != TkEnd) {
    bool IsItem = isWord("MENUITEM");
    if (!IsItem && !isWord("POPUP")) {
      error(2122, "unknown menu subtype");
      continue;
    }
    drop();
    if (IsItem && isWord("SEPARATOR")) {
      drop();
      List.addDefinition(std::make_unique<MenuSeparator>());
      continue;
    }
    StringRef Caption = "\"\"";
    skipParens(")");
    if (peek().Kind == TkString) {
      Caption = take().Text;
      skipParens(")");
    } else {
      noString(2126, "expected menu string", /*Skip=*/false);
      if (IsItem)
        continue;
    }
    if (IsItem) {
      skipParens("),");
      RCInt ID = 0;
      if (!parseExpr(ID)) {
        error(2125, "expected ID value for menu item");
        continue;
      }
      uint16_t Flags = ParseFlags();
      List.addDefinition(
          std::make_unique<MenuItem>(Caption, uint32_t(ID) & 0xFFFF, Flags));
      continue;
    }
    skipComma();
    uint16_t Flags = ParseFlags();
    if (peek().Kind != TkBegin)
      error(2121, "BEGIN expected in menu");
    drop();
    MenuDefinitionList Items;
    parseMenuItems(Items);
    List.addDefinition(
        std::make_unique<PopupItem>(Caption, Flags, std::move(Items)));
  }
  drop();
}

// For errors in the block of a MENUEX rc.exe has no text (it prints an empty
// line); the texts here are ours, with no number.
enum MenuExError { MxString = 1, MxArgument, MxItem, MxEmpty };

std::unique_ptr<RCResource> RcExeParser::parseMenuEx() {
  uint16_t Flags = parseRawFlags(RCResource::getDefaultMemoryFlags());
  OptionalStmtList Stmts = parseStmtsToBegin(2121, "BEGIN expected in menu");
  MenuDefinitionList Items;
  checkWords(true);
  SaveAndRestore SignInNumbers(AllowSign, true);
  parseMenuExItems(Items);
  auto Res = std::make_unique<MenuExResource>(std::move(Items), Flags);
  Res->OptStatements = std::make_unique<OptionalStmtList>(std::move(Stmts));
  return Res;
}

void RcExeParser::parseMenuExItems(MenuDefinitionList &List) {
  SaveAndRestore Nested(NestingDepth, NestingDepth + 1);
  checkNesting();
  if (peek().Kind == TkEnd)
    error(0, "empty menus not allowed", MxEmpty);
  while (peek().Kind != TkEnd) {
    bool IsItem = isWord("MENUITEM");
    if (!IsItem && !isWord("POPUP")) {
      error(0, "expected MENUITEM, POPUP or END in menu", MxItem);
      continue;
    }
    drop();
    StringRef Caption = "\"\"";
    // It may be in parentheses (which need not match).
    skipParens("()");
    if (peek().Kind == TkString) {
      Caption = take().Text;
      skipParens("()");
    } else {
      error(0, "expected menu string", MxString);
    }

    auto IsStop = [&]() {
      if (peek().Kind == TkBegin || peek().Kind == TkEof)
        return true;
      return IsItem &&
             (peek().Kind == TkEnd || isWord("MENUITEM") || isWord("POPUP"));
    };
    uint32_t Args[4] = {0, 0, 0, 0};
    unsigned Max = IsItem ? 3 : 4, N = 0;
    while (!IsStop()) {
      if (!isPunct(',')) {
        error(0, "unexpected value in menu item", MxArgument);
        drop();
        continue;
      }
      if (N == Max) {
        // A last comma may follow.
        Token Comma = take();
        if (IsStop())
          break;
        toRaw();
        Pos = Comma.Text.data() - Text.data();
        error(2235, "too many arguments supplied");
        break;
      }
      drop();
      RCInt V = 0;
      if (parseExpr(V))
        Args[N] = V;
      else if (!isPunct(',') && !IsStop()) {
        error(0, "unexpected value in menu item", MxArgument);
        drop();
      }
      ++N;
    }
    if (IsItem) {
      List.addDefinition(
          std::make_unique<MenuExItem>(Caption, Args[0], Args[1], Args[2]));
      continue;
    }
    if (peek().Kind == TkBegin)
      drop();
    else
      error(2121, "BEGIN expected in menu");
    MenuDefinitionList Items;
    parseMenuExItems(Items);
    List.addDefinition(std::make_unique<PopupExItem>(
        Caption, Args[0], Args[1], Args[2], Args[3], std::move(Items)));
  }
  drop();
}

//===-- DIALOG and DIALOGEX -----------------------------------------------===//

static int controlClass(StringRef Word) {
  return StringSwitch<int>(Word.upper())
      .Case("BUTTON", Control::ClsButton)
      .Case("EDIT", Control::ClsEdit)
      .Case("STATIC", Control::ClsStatic)
      .Case("LISTBOX", Control::ClsListBox)
      .Case("SCROLLBAR", Control::ClsScrollBar)
      .Case("COMBOBOX", Control::ClsComboBox)
      .Default(0);
}

std::unique_ptr<RCResource> RcExeParser::parseDialog(bool IsExtended) {
  uint16_t Flags = parseRawFlags(RCResource::getDefaultMemoryFlags());
  static const char DialogConstant[] = "expected numerical dialog constant";
  SaveAndRestore NotInNumbers(AllowNot, true);
  SaveAndRestore SignInNumbers(AllowSign, true);
  checkWords(false);
  uint32_t Loc[4];
  for (uint32_t &L : Loc) {
    unsigned Before = Diag.errors();
    if (&L != &Loc[0])
      skipComma();
    L = parseNumber(2108, DialogConstant, /*IsLoose=*/&L != &Loc[0]);
    if (Diag.errors() == Before && !CheckWords)
      checkWords(true);
  }
  checkWords(true);
  uint32_t HelpID = 0;
  if (IsExtended && skipComma()) {
    RCInt V = 0;
    SaveAndRestore Loose(LooseParens, true);
    if (parseExpr(V))
      HelpID = V;
  }

  OptionalStmtList Stmts;
  while (peek().Kind != TkBegin) {
    if (parseCommonStmt(Stmts))
      continue;
    StringRef Word = peek().Kind == TkWord ? peek().Text : StringRef();
    if (Word.equals_insensitive("CAPTION")) {
      drop();
      skipParens(")");
      if (peek().Kind == TkString) {
        Stmts.addStmt(std::make_unique<CaptionStmt>(take().Text));
        skipParens(")");
      } else {
        noString(2119, "expecting quoted string in dialog title");
      }
    } else if (Word.equals_insensitive("CLASS")) {
      drop();
      skipParens(")");
      if (peek().Kind == TkString) {
        Stmts.addStmt(std::make_unique<ClassStmt>(IntOrString(take().Text)));
        skipParens(")");
      } else if (RCInt V = 0; parseExpr(V)) {
        Stmts.addStmt(
            std::make_unique<ClassStmt>(IntOrString(uint32_t(V) & 0xFFFF)));
      } else {
        error(2120, "expecting quoted string in dialog class");
        drop();
      }
    } else if (Word.equals_insensitive("MENU")) {
      drop();
      // A name like the ones of statements.
      if (!rawEof()) {
        StringRef Raw = rawToken();
        IntOrString Menu = nameOf(Raw);
        uint32_t V;
        if (!Raw.getAsInteger(10, V))
          Menu = IntOrString(V & 0xFFFF);
        Stmts.addStmt(std::make_unique<MenuStmt>(Menu));
      }
    } else if (Word.equals_insensitive("STYLE") ||
               Word.equals_insensitive("EXSTYLE")) {
      bool IsStyle = Word.equals_insensitive("STYLE");
      drop();
      skipParens("),");
      IntWithNotMask V;
      if (!parseStyleExpr(V))
        continue;
      if (IsStyle)
        Stmts.addStmt(std::make_unique<StyleStmt>(V.getValue()));
      else
        Stmts.addStmt(std::make_unique<ExStyleStmt>(V.getValue()));
    } else if (Word.equals_insensitive("FONT")) {
      drop();
      RCInt Size = 0;
      if (!parseExpr(Size))
        error(2117, "expected numeric point size");
      skipComma();
      StringRef Face = "\"\"";
      skipParens("),");
      if (peek().Kind == TkString) {
        Face = take().Text;
        skipParens(")");
      } else {
        noString(2118, "expected font face name");
      }
      uint32_t Args[3] = {0, 0, 1};
      if (IsExtended)
        for (uint32_t &Arg : Args) {
          if (!skipComma())
            break;
          RCInt V = 0;
          if (&Arg == &Args[1]) { // One number.
            skipParens("()");
            if (!isNumberStart())
              break;
            V = parseTerm(here(), 0).getValue();
            skipParens(")");
          } else {
            SaveAndRestore Loose(LooseParens, true);
            if (!parseExpr(V))
              break;
          }
          Arg = V;
        }
      Stmts.addStmt(std::make_unique<FontStmt>(uint32_t(Size) & 0xFFFF, Face,
                                               Args[0] & 0xFFFF, Args[1] & 0xFF,
                                               Args[2] & 0xFF));
    } else {
      error(2112, "BEGIN expected in dialog");
      drop();
      return nullptr;
    }
  }
  drop();

  auto Dialog =
      std::make_unique<DialogResource>(Loc[0], Loc[1], Loc[2], Loc[3], HelpID,
                                       std::move(Stmts), IsExtended, Flags);
  std::vector<uint32_t> IDs;
  while (peek().Kind != TkEnd) {
    StringRef Type = peek().Kind == TkWord ? peek().Text : StringRef();
    auto Info = Control::SupportedCtls.find(Type.upper());
    if (Type.empty() || Info == Control::SupportedCtls.end()) {
      error(2111, "invalid control type");
      error(2113, "END expected in dialog");
      drop();
      return nullptr;
    }
    bool IsControl = Type.equals_insensitive("CONTROL");
    drop();
    skipComma();
    IntOrString Title{StringRef()};
    if (Info->getValue().HasTitle) {
      // It may be in parentheses (which need not match); they and commas are
      // skipped, and a number is only one.
      SaveAndRestore NoNot(AllowNot, false);
      skipParens("(),");
      if (peek().Kind == TkString) {
        Title = take().Text;
      } else if (peek().Kind == TkInt || isPunct('-') || isPunct('~')) {
        Title = IntOrString(uint32_t(parseTerm(here(), 0).getValue()) & 0xFFFF);
      } else {
        error(2115, "text string or ordinal expected in control");
        drop();
      }
      skipParens("),");
    }
    skipComma();
    RCInt ID = 0;
    const char *IDWhere = here();
    // (So the title "(100+5)" is 100, and the ID is 5.)
    bool HasID;
    {
      SaveAndRestore Loose(LooseParens, isWord("NOT"));
      HasID = parseExpr(ID);
    }
    if (!HasID) {
      error(2116, "expecting number for ID");
    } else {
      uint32_t V = IsExtended ? uint32_t(ID) : uint32_t(ID) & 0xFFFF;
      bool IsNone = V == (IsExtended ? ~0U : 0xFFFFU);
      if (!IsNone && llvm::is_contained(IDs, V))
        Diag.warning(IDWhere, 2182, "duplicate dialog control ID " + Twine(V));
      IDs.push_back(V);
    }

    IntOrString Class = uint32_t(Info->getValue().CtlClass);
    std::optional<IntWithNotMask> Style;
    if (IsControl) {
      // rc.exe takes more than one comma here and after the style.
      if (skipComma() && skipComma())
        skipComma();
      RCInt V = 0;
      skipParens(")");
      if (peek().Kind == TkString) {
        Class = peek().Text;
        std::string Name = peek().Text.lower();
        StringRef Inner = Name;
        Inner.consume_front("l");
        if (int Atom = controlClass(Inner.trim('"')))
          Class = uint32_t(Atom);
        drop();
      } else if (parseExpr(V)) {
        // A number is a string of its low byte, with its sign.
        uint16_t Char = uint16_t(int16_t(int8_t(uint32_t(V) & 0xFF)));
        Class = IntOrString(
            Char ? Saver.save("L\"\\x" + Twine(utohexstr(Char)) + "\"")
                 : StringRef("\"\""));
      } else if (int Atom =
                     peek().Kind == TkWord ? controlClass(peek().Text) : 0) {
        Class = IntOrString(uint32_t(Atom));
        drop();
      } else {
        error(2114, "expected control class name");
        drop();
      }
      skipParens("),");
      IntWithNotMask S;
      if (parseStyleExpr(S))
        Style = S;
      else
        drop();
      if (!skipComma())
        error(2108, DialogConstant);
    }
    uint32_t Rect[4];
    for (uint32_t &R : Rect) {
      if (&R == &Rect[0])
        skipParens("),");
      else
        skipComma();
      R = parseNumber(2108, DialogConstant, /*IsLoose=*/&R != &Rect[0]);
    }

    std::optional<uint32_t> ExStyle, CtlHelpID;
    if (!IsControl && skipComma()) {
      IntWithNotMask S;
      if (parseStyleExpr(S))
        Style = S;
    }
    if (skipComma()) {
      IntWithNotMask S;
      if (parseStyleExpr(S))
        ExStyle = uint32_t(S.getValue());
    }
    if (IsExtended && skipComma()) {
      RCInt V = 0;
      SaveAndRestore Loose(LooseParens, true);
      if (parseExpr(V))
        CtlHelpID = uint32_t(V);
    }
    std::vector<IntOrString> Extra;
    if (IsExtended && peek().Kind == TkBegin) {
      drop();
      parseData(Extra);
      checkWords(true);
    }
    Control Ctl(Saver.save(Type.upper()), Title, ID, Rect[0], Rect[1], Rect[2],
                Rect[3], Style, ExStyle, CtlHelpID, Class);
    Ctl.ExtraData = std::move(Extra);
    Dialog->addControl(std::move(Ctl));
  }
  drop();
  return Dialog;
}

//===-- TOOLBAR -----------------------------------------------------------===//

std::unique_ptr<RCResource> RcExeParser::parseToolbar() {
  uint16_t Flags = parseRawFlags(UserDefinedResource::getDefaultMemoryFlags());
  static const char Constant[] = "expected numerical toolbar constant";
  checkWords(true);
  uint32_t Width, Height;
  {
    SaveAndRestore SignInNumbers(AllowSign, true);
    Width = parseNumber(2250, Constant);
    skipComma();
    Height = parseNumber(2250, Constant, /*IsLoose=*/true);
  }
  OptionalStmtList Stmts;
  while (peek().Kind != TkBegin) {
    if (parseCommonStmt(Stmts))
      continue;
    error(2251, "BEGIN expected in toolbar");
    drop();
  }
  drop();
  std::vector<uint32_t> IDs;
  while (peek().Kind != TkEnd) {
    if (isWord("SEPARATOR")) {
      drop();
      IDs.push_back(0);
    } else if (isWord("BUTTON")) {
      drop();
      RCInt V = 0;
      if (!parseExpr(V)) {
        error(2250, Constant);
        error(2250, Constant);
      }
      IDs.push_back(V);
    } else if (peek().Kind == TkEof) {
      error(2252, "END expected in toolbar");
    } else {
      error(2253, "unknown toolbar item type");
      drop();
    }
  }
  if (IDs.empty())
    error(2254, "empty toolbars not allowed");
  drop();
  std::vector<IntOrString> Data{IntOrString(1U), IntOrString(Width & 0xFFFF),
                                IntOrString(Height & 0xFFFF),
                                IntOrString(uint32_t(IDs.size()) & 0xFFFF)};
  for (uint32_t ID : IDs)
    Data.push_back(IntOrString(ID & 0xFFFF));
  auto Res = std::make_unique<UserDefinedResource>(IntOrString(241U),
                                                   std::move(Data), Flags);
  Res->OptStatements = std::make_unique<OptionalStmtList>(std::move(Stmts));
  return Res;
}

//===-- VERSIONINFO -------------------------------------------------------===//

std::unique_ptr<RCResource> RcExeParser::parseVersionInfo() {
  using Fixed = VersionInfoResource::VersionInfoFixed;
  uint16_t Flags = parseRawFlags(VersionInfoResource::getDefaultMemoryFlags());
  checkWords(false);
  Fixed FixedInfo;
  while (peek().Kind != TkBegin) {
    auto Type = peek().Kind == TkWord ? Fixed::getFixedType(peek().Text)
                                      : Fixed::FtUnknown;
    if (!Fixed::isTypeSupported(Type)) {
      error(2167, "unrecognized VERSIONINFO field;  BEGIN or comma expected");
      continue;
    }
    drop();
    checkWords(true);
    bool IsVersion = Fixed::isVersionType(Type);
    SmallVector<uint32_t, 4> Values;
    for (unsigned I = 0; I != (IsVersion ? 4U : 1U); ++I) {
      if (I && !skipComma())
        break;
      RCInt V = 0;
      if (!parseExpr(V)) {
        if (IsVersion)
          error(2127, "version WORDs separated by commas expected");
        else
          error(2128, "DWORD expected");
        drop();
        break;
      }
      if (IsVersion && V.isLong())
        error(2127, "version WORDs separated by commas expected");
      Values.push_back(IsVersion ? uint32_t(V) & 0xFFFF : uint32_t(V));
    }
    Values.resize(IsVersion ? 4 : 1);
    FixedInfo.setValue(Type, Values);
  }
  drop();
  VersionInfoBlock Main{StringRef()};
  checkWords(true);
  parseVersionBlock(Main);
  return std::make_unique<VersionInfoResource>(std::move(Main),
                                               std::move(FixedInfo), Flags);
}

// The values of a VALUE or BLOCK.
void RcExeParser::parseVersionValues(VersionInfoValue &Value) {
  bool HadComma = skipComma();
  while (true) {
    bool More = skipComma();
    HadComma |= More;
    if (More)
      continue;
    RCInt V = 0;
    if (isPunct(')')) { // Nothing.
      drop();
      continue;
    }
    if (peek().Kind == TkString) {
      Value.Values.push_back(take().Text);
    } else if (isNumberStart() && parseExpr(V)) {
      Value.Values.push_back(V.isLong() ? V : RCInt(uint32_t(V) & 0xFFFF));
    } else {
      if (peek().Kind != TkBegin && peek().Kind != TkEnd && !isWord("VALUE") &&
          !isWord("BLOCK"))
        error(2133, "unexpected value in value data");
      return;
    }
    Value.HasPrecedingComma.push_back(HadComma);
    HadComma = false;
  }
}

void RcExeParser::parseVersionBlock(VersionInfoBlock &Block) {
  SaveAndRestore Nested(NestingDepth, NestingDepth + 1);
  checkNesting();
  while (peek().Kind != TkEnd) {
    bool IsBlock = isWord("BLOCK");
    if (!IsBlock && !isWord("VALUE")) {
      error(2132, "expected VALUE, BLOCK, or END keyword");
      continue;
    }
    drop();
    StringRef Key = "\"\"";
    skipParens(")");
    if (peek().Kind == TkString) {
      Key = take().Text;
      skipParens(")");
    } else {
      noString(2131, "expecting quoted string for key");
    }
    auto Value = std::make_unique<VersionInfoValue>(
        Key, std::vector<IntOrString>(), BitVector());
    parseVersionValues(*Value);
    if (!IsBlock) {
      Block.addStmt(std::move(Value));
      continue;
    }
    if (peek().Kind != TkBegin)
      error(2129, "BEGIN expected in VERSIONINFO resource");
    drop();
    auto Inner = std::make_unique<VersionInfoBlock>(Key);
    Inner->Values = std::move(Value->Values);
    Inner->HasPrecedingComma = std::move(Value->HasPrecedingComma);
    parseVersionBlock(*Inner);
    Block.addStmt(std::move(Inner));
  }
  drop();
}

} // namespace rc
} // namespace llvm
