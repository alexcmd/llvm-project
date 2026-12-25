//===-- ResourceScriptRcParser.h --------------------------------*- C++-*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===---------------------------------------------------------------------===//
//
// openrt RC-MESSAGES: the parser of the rc mode. It reads a script as rc.exe
// does (observed): what it accepts, its messages, where they are, and how it
// goes on after an error. The windres mode uses RCParser.
//
//===---------------------------------------------------------------------===//

#ifndef LLVM_TOOLS_LLVMRC_RESOURCESCRIPTRCPARSER_H
#define LLVM_TOOLS_LLVMRC_RESOURCESCRIPTRCPARSER_H

#include "CodePageSupport.h"
#include "ResourceScriptRcPreprocessor.h"
#include "ResourceScriptStmt.h"
#include "llvm/Support/Allocator.h"
#include "llvm/Support/ConvertUTF.h"
#include "llvm/Support/StringSaver.h"

#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace llvm {
namespace rc {

/// An error with rc.exe's number, e.g. from the writer.
class RcMessageError : public ErrorInfo<RcMessageError> {
public:
  RcMessageError(unsigned Code, const Twine &Text)
      : Code(Code), Text(Text.str()) {}
  void log(raw_ostream &OS) const override { OS << Text; }
  std::error_code convertToErrorCode() const override {
    return std::make_error_code(std::errc::invalid_argument);
  }

  unsigned Code;
  std::string Text;
  static char ID;
};

/// Prints messages as rc.exe, on standard output: "file(line) : error
/// RC<code> : text". Like rc.exe, ends the run (the exit code is the number of
/// errors) on an error with the same number and line as the last one (in any
/// file), which is not printed, and on the third error in a row on one line.
class RcDiagnostics {
public:
  RcDiagnostics(StringRef Text, ArrayRef<SourceLine> Lines, StringRef File)
      : Text(Text), Lines(Lines), File(File.str()) {}

  /// \p Where is in the script (its end: the end of the file); \p Token is the
  /// current token when that is not \p Where. Code 0 prints no number (rc.exe
  /// has no text for the message); \p Kind tells such messages apart.
  void error(const char *Where, unsigned Code, const Twine &Message,
             const char *Token = nullptr, unsigned Kind = 0);
  /// The error rc.exe reports for line 0.
  void errorAtLine0(unsigned Code, const Twine &Message);
  void warning(const char *Where, unsigned Code, const Twine &Message);
  /// A message that does not count.
  void note(const char *Where, StringRef Kind, unsigned Code,
            const Twine &Message);
  /// Reports and ends the run.
  [[noreturn]] void fatal(const char *Where, unsigned Code,
                          const Twine &Message);

  unsigned errors() const { return NumErrors; }
  [[noreturn]] void exitWithErrors() const;

private:
  std::pair<StringRef, unsigned> lineOf(const char *Where) const;
  void print(StringRef File, unsigned Line, StringRef Kind, unsigned Code,
             const Twine &Message) const;

  StringRef Text;
  ArrayRef<SourceLine> Lines;
  std::string File;
  unsigned NumErrors = 0;
  unsigned LastCode = ~0U, LastLine = 0;
  unsigned LastTokenLine = 0, AtLine = 0;
};

class RcExeParser {
public:
  /// The characters of a string literal.
  using DecodeFn = std::function<std::vector<UTF16>(StringRef)>;

  RcExeParser(StringRef Text, DecodeFn Decode, RcDiagnostics &Diag,
              uint32_t LangId, bool Comments);

  /// The longest string, in characters.
  void setMaxString(size_t Length) { MaxString = Length; }

  /// The next statement; null at the end of the script. \p Where is the
  /// position for an error in writing it. Errors go to the diagnostics.
  std::unique_ptr<RCResource> next(const char *&Where);

private:
  enum TokKind { TkEof, TkInt, TkString, TkWord, TkBegin, TkEnd, TkPunct };
  struct Token {
    TokKind Kind = TkEof;
    StringRef Text;
    RCInt Value = 0;
    const char *end() const { return Text.data() + Text.size(); }
  };

  // Lexing. Tokens are read one by one, so that a message for a bad token
  // comes after the ones for the statements before it.
  void skipSpace();
  Token lex();
  const Token &peek();
  Token take();
  void drop() { (void)take(); }
  const char *here() { return peek().Text.data(); }
  bool isPunct(char C) { return peek().Kind == TkPunct && peek().Text[0] == C; }
  bool isWord(StringRef W) {
    return peek().Kind == TkWord && peek().Text.equals_insensitive(W);
  }
  bool skipComma();
  void skipParens(StringRef Chars);
  void noString(unsigned Code, const Twine &Message, bool Skip = true);
  // Whether a word has to be a keyword of rc.exe ("RC2104").
  void checkWords(bool Check);
  // Starts over with raw text at the current token.
  void toRaw();
  StringRef rawToken();
  StringRef rawWord();
  bool rawEof();
  bool isDigitAt(size_t At) {
    size_t Length;
    return rcDigit(Text.substr(At), Length) >= 0;
  }

  // Errors.
  void error(unsigned Code, const Twine &Message, unsigned Kind = 0) {
    Diag.error(here(), Code, Message, here(), Kind);
  }

  // Expressions, menus and version blocks in others.
  void checkNesting() {
    if (NestingDepth > 10000)
      Diag.fatal(here(), 1067, "compiler limit : nested too deeply");
  }
  unsigned NestingDepth = 0;

  // Expressions.
  bool isNumberStart();
  bool parseExpr(RCInt &Value);
  bool isNext(StringRef Chars);
  bool isOperator();
  IntWithNotMask parseExprRest(IntWithNotMask Value, const char *Start,
                               unsigned Depth);
  IntWithNotMask parseTerm(const char *Start, unsigned Depth);
  IntWithNotMask parseOperand(const char *Start, unsigned Depth);
  bool parseStyleExpr(IntWithNotMask &Value);
  // A number; else the error.
  uint32_t parseNumber(unsigned Code, const Twine &Message,
                       bool IsLoose = false);

  // Statements.
  std::unique_ptr<RCResource> parseLanguage(bool &Ok);
  bool parseCommonStmt(OptionalStmtList &Stmts);
  OptionalStmtList parseStmtsToBegin(unsigned Code, const Twine &Message);
  uint16_t parseRawFlags(uint16_t Flags);
  IntOrString nameOf(StringRef Raw);
  std::unique_ptr<RCResource> parseFile(StringRef TypeName, IntOrString Type,
                                        bool AllowBlock, const char *&Where);
  bool parseData(std::vector<IntOrString> &Data);
  std::unique_ptr<RCResource> parseStringTable();
  std::unique_ptr<RCResource> parseAccelerators();
  void checkAccelerator(const Token &Key);
  std::unique_ptr<RCResource> parseMenu();
  void parseMenuItems(MenuDefinitionList &List);
  std::unique_ptr<RCResource> parseMenuEx();
  void parseMenuExItems(MenuDefinitionList &List);
  std::unique_ptr<RCResource> parseDialog(bool IsExtended);
  std::unique_ptr<RCResource> parseToolbar();
  std::unique_ptr<RCResource> parseVersionInfo();
  std::unique_ptr<RCResource> parseDlgInclude();
  void parseVersionBlock(VersionInfoBlock &Block);
  void parseVersionValues(VersionInfoValue &Value);

  StringRef Text;
  DecodeFn Decode;
  RcDiagnostics &Diag;
  size_t Pos = 0;
  size_t MaxString = 4097;
  // C comments may be in the text (it is not preprocessed).
  bool Comments;
  bool HaveToken = false;
  bool CheckWords = false;
  // Whether NOT may be in a number (in a dialog).
  bool AllowNot = false;
  // Whether parentheses in a number need not match.
  bool LooseParens = false;
  // Whether a number may have a "+" in front.
  bool AllowSign = false;
  Token Current;
  // The text of the last word, number or string, which rc.exe shows in some
  // messages.
  std::string LastText;
  std::string LastNumber;

  // The strings so far, by language and id.
  std::map<std::pair<uint32_t, uint16_t>, std::string> Strings;
  std::set<uint32_t> FontIDs;
  uint32_t Language, BlockLanguage = 0;

  BumpPtrAllocator Alloc;
  StringSaver Saver{Alloc};
};

/// The value of an accelerator key "x", "^x" or "xy" (its characters), as
/// rc.exe has it.
uint16_t acceleratorKey(ArrayRef<UTF16> Key, bool IsVirtKey);

} // namespace rc
} // namespace llvm

#endif
