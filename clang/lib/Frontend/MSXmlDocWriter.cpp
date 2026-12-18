//===--- MSXmlDocWriter.cpp - cl /doc XML documentation file --------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// CL-DOC: clang-cl /doc[file] writes the .xdc file cl writes for a C++
// source: the /// and /** */ comments at the start of a line, attached to
// the next declaration, as XML members named the way cl names them. The
// format, the names and the diagnostics (C4632, C4634, C4635, C4638, C4641)
// were learned from black-box probes of cl 14.51.
//
// A comment goes to the next declaration, also across an #include. In a
// function body: a local variable without an initializer, a local class,
// enum or typedef, or a member function of a local class discards it with
// C4634 (a field of a local class is documented); a statement, an
// initialized local, the end of a block or of a lambda's body discards it
// with C4634 and so does the end of the body; after a statement discarded one, comments
// are dropped silently until the next declaration or the end of the body.
// In a template body (also one clang-cl parses late: its stored tokens) a
// declaration discards a comment with C4634, a statement drops it silently.
//
//===----------------------------------------------------------------------===//

#include "clang/AST/ASTConsumer.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclFriend.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/ExprCXX.h"
#include "clang/AST/StmtCXX.h"
#include "clang/Basic/OperatorKinds.h"
#include "clang/Basic/CharInfo.h"
#include "clang/Basic/DiagnosticFrontend.h"
#include "clang/Basic/SourceManager.h"
#include "clang/Frontend/ASTConsumers.h"
#include "clang/Frontend/CompilerInstance.h"
#include "clang/Lex/PPCallbacks.h"
#include "clang/Lex/Preprocessor.h"
#include "clang/Sema/Sema.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/Support/ConvertUTF.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/IOSandbox.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/raw_ostream.h"
#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <vector>

using namespace clang;

namespace {

//===----------------------------------------------------------------------===//
// Text helpers
//===----------------------------------------------------------------------===//

void appendUTF8(std::string &Out, uint32_t C) {
  char Buf[8];
  char *P = Buf;
  if (llvm::ConvertCodePointToUTF8(C, P))
    Out.append(Buf, P);
}

// cl reads a source without a byte order mark in the ANSI code page (1252):
// each byte is one character, written as UTF-8 to the .xdc file.
std::string sourceToUTF8(StringRef S, bool IsUTF8) {
  if (IsUTF8)
    return S.str();
  static const uint16_t CP1252[32] = {
      0x20AC, 0x81,   0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
      0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x8D,   0x017D, 0x8F,
      0x90,   0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
      0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x9D,   0x017E, 0x0178};
  std::string Out;
  Out.reserve(S.size());
  for (char Ch : S) {
    unsigned char C = static_cast<unsigned char>(Ch);
    if (C < 0x80)
      Out += Ch;
    else if (C < 0xA0)
      appendUTF8(Out, CP1252[C - 0x80]);
    else
      appendUTF8(Out, C);
  }
  return Out;
}

std::string escapeAttr(StringRef S) {
  std::string Out;
  for (char C : S) {
    switch (C) {
    case '&': Out += "&amp;"; break;
    case '<': Out += "&lt;"; break;
    case '>': Out += "&gt;"; break;
    case '"': Out += "&quot;"; break;
    case '\n': Out += "&#xA;"; break;
    case '\r': Out += "&#xD;"; break;
    default: Out += C; break;
    }
  }
  return Out;
}

std::string toCRLF(StringRef S) {
  std::string Out;
  for (char C : S) {
    if (C == '\n')
      Out += "\r\n";
    else
      Out += C;
  }
  return Out;
}

//===----------------------------------------------------------------------===//
// Doc comment scanning
//===----------------------------------------------------------------------===//

struct DocPiece {
  SourceLocation Loc;
  std::string Text; // UTF-8, lines separated by '\n'
};

// The text of /** ... */: the first line loses one space (and goes when
// empty); the other lines lose the prefix of blanks, '*' and blanks they all
// share (when it has the star); blank lines become empty.
std::string blockCommentText(StringRef Content) {
  SmallVector<StringRef, 8> Lines;
  Content.split(Lines, '\n');
  for (StringRef &L : Lines)
    if (L.ends_with("\r"))
      L = L.drop_back();
  std::optional<std::string> Prefix;
  for (size_t K = 1; K < Lines.size(); ++K) {
    StringRef L = Lines[K];
    if (L.trim().empty())
      continue;
    size_t E = L.find_first_not_of(" \t");
    if (E != StringRef::npos && L[E] == '*')
      E = L.find_first_not_of(" \t", E + 1);
    std::string Pat = L.take_front(E).str();
    if (Pat.find('*') == std::string::npos) {
      Prefix = std::string();
      break;
    }
    if (!Prefix) {
      Prefix = Pat;
      continue;
    }
    size_t N = 0;
    while (N < Prefix->size() && N < Pat.size() && (*Prefix)[N] == Pat[N])
      ++N;
    Prefix->resize(N);
  }
  bool Strip = Prefix && Prefix->find('*') != std::string::npos;

  std::string Out;
  bool Any = false;
  for (size_t K = 0; K != Lines.size(); ++K) {
    StringRef L = Lines[K];
    if (K == 0) {
      L.consume_front(" ");
      if (L.trim().empty())
        continue;
    } else if (L.trim().empty()) {
      L = StringRef();
    } else if (Strip) {
      L = L.drop_front(Prefix->size());
    }
    if (Any)
      Out += '\n';
    Out += L;
    Any = true;
  }
  return Out;
}

// Doc comments start a line: "///" (not "////") and "/**" (not "/***" or
// "/**/"). A /// after code on the same line is not one.
void scanFile(StringRef Buf, SourceLocation Start, std::vector<DocPiece> &Out) {
  bool IsUTF8 = Buf.starts_with("\xEF\xBB\xBF");
  size_t N = Buf.size(), I = IsUTF8 ? 3 : 0;
  bool LineStart = true;
  char Prev = 0;
  while (I < N) {
    char C = Buf[I];
    if (C == '\n') {
      LineStart = true;
      ++I;
      continue;
    }
    if (C == ' ' || C == '\t' || C == '\r' || C == '\f' || C == '\v') {
      ++I;
      continue;
    }
    if (C == '/' && I + 1 < N && Buf[I + 1] == '/') {
      size_t E = Buf.find('\n', I);
      if (E == StringRef::npos)
        E = N;
      if (LineStart && I + 2 < N && Buf[I + 2] == '/' &&
          !(I + 3 < N && Buf[I + 3] == '/')) {
        StringRef T = Buf.slice(I + 3, E);
        if (T.ends_with("\r"))
          T = T.drop_back();
        T.consume_front(" ");
        Out.push_back({Start.getLocWithOffset(I), sourceToUTF8(T, IsUTF8)});
      }
      I = E;
      continue;
    }
    if (C == '/' && I + 1 < N && Buf[I + 1] == '*') {
      size_t E = Buf.find("*/", I + 2);
      bool Doc = LineStart && I + 2 < N && Buf[I + 2] == '*' &&
                 !(I + 3 < N && (Buf[I + 3] == '*' || Buf[I + 3] == '/'));
      if (Doc) {
        StringRef Content =
            Buf.slice(I + 3, E == StringRef::npos ? N : E);
        Out.push_back({Start.getLocWithOffset(I),
                       sourceToUTF8(blockCommentText(Content), IsUTF8)});
      }
      I = E == StringRef::npos ? N : E + 2;
      continue;
    }
    if (C == '"' && Prev == 'R') {
      size_t Open = Buf.find('(', I + 1);
      if (Open != StringRef::npos) {
        std::string End = (")" + Buf.slice(I + 1, Open) + "\"").str();
        size_t E = Buf.find(End, Open + 1);
        I = E == StringRef::npos ? N : E + End.size();
        LineStart = false;
        Prev = '"';
        continue;
      }
    }
    if (C == '"' || (C == '\'' && !isDigit(Prev))) {
      size_t J = I + 1;
      while (J < N && Buf[J] != C && Buf[J] != '\n')
        J += Buf[J] == '\\' ? 2 : 1;
      // An unterminated literal ends at the line end (kept for LineStart).
      I = J < N && Buf[J] == '\n' ? J : std::min(J + 1, N);
      LineStart = false;
      Prev = C;
      continue;
    }
    LineStart = false;
    Prev = C;
    ++I;
  }
}

class SkippedRanges : public PPCallbacks {
  std::shared_ptr<std::vector<SourceRange>> Ranges;
  std::shared_ptr<std::vector<FileID>> Files;

public:
  SkippedRanges(std::shared_ptr<std::vector<SourceRange>> R,
                std::shared_ptr<std::vector<FileID>> F)
      : Ranges(std::move(R)), Files(std::move(F)) {}
  void SourceRangeSkipped(SourceRange Range, SourceLocation EndifLoc) override {
    Ranges->push_back(Range);
  }
  // Every file entered: a comment at the end of a header that declares
  // nothing still goes to the next declaration.
  void LexedFileChanged(FileID FID, LexedFileChangeReason Reason,
                        SrcMgr::CharacteristicKind FileType, FileID PrevFID,
                        SourceLocation Loc) override {
    if (Reason == LexedFileChangeReason::EnterFile && FID.isValid())
      Files->push_back(FID);
  }
};

//===----------------------------------------------------------------------===//
// XML check and re-serialization (cl rewrites what it accepts)
//===----------------------------------------------------------------------===//

class XmlReader {
  StringRef S;
  size_t P = 0;
  SmallVector<std::string, 8> Stack;
  bool TopDone = false; // a top-level element was closed
  bool TopText = false; // text outside every element

public:
  struct Frag {
    std::string Text;
    bool IsCref = false;
  };
  std::vector<Frag> Out;
  std::string Error;

  explicit XmlReader(StringRef S) : S(S) {}

  bool run() {
    Out.push_back({});
    while (P < S.size()) {
      char C = S[P];
      if (C == '<') {
        if (!markup())
          return false;
        continue;
      }
      if (C == '&') {
        std::string D;
        if (!reference(D))
          return false;
        text(D);
        continue;
      }
      text(S.substr(P, 1));
      ++P;
    }
    if (!Stack.empty()) {
      if (TopDone)
        return fail("Only one top level element is allowed in an XML "
                    "document.");
      std::string M = "The following tags were not closed: ";
      M += llvm::join(Stack, ", ");
      M += ".";
      return fail(M);
    }
    return true;
  }

private:
  static bool isWS(char C) {
    return C == ' ' || C == '\t' || C == '\r' || C == '\n';
  }
  static bool isNameStart(char C) {
    return isAsciiIdentifierStart(C) || C == ':' ||
           static_cast<unsigned char>(C) >= 0x80;
  }
  static bool isNameChar(char C) {
    return isNameStart(C) || isDigit(C) || C == '-' || C == '.';
  }

  bool fail(StringRef Msg) {
    if (Error.empty())
      Error = Stack.empty() && TopText
                  ? "Invalid at the top level of the document."
                  : Msg.str();
    return false;
  }
  void emit(StringRef T) {
    if (Out.back().IsCref)
      Out.push_back({});
    Out.back().Text += T;
  }
  void text(StringRef T) {
    std::string E;
    for (char C : T) {
      if (Stack.empty() && !isWS(C))
        TopText = true;
      switch (C) {
      case '&': E += "&amp;"; break;
      case '<': E += "&lt;"; break;
      case '>': E += "&gt;"; break;
      case '\n': E += "\r\n"; break;
      default: E += C; break;
      }
    }
    emit(E);
  }
  std::string name() {
    size_t B = P;
    while (P < S.size() && isNameChar(S[P]))
      ++P;
    return S.slice(B, P).str();
  }
  void skipWS() {
    while (P < S.size() && isWS(S[P]))
      ++P;
  }

  bool reference(std::string &D) {
    ++P; // '&'
    if (P >= S.size() || isWS(S[P]))
      return fail("Whitespace is not allowed at this location.");
    if (S[P] == '#') {
      ++P;
      bool Hex = P < S.size() && S[P] == 'x';
      if (Hex)
        ++P;
      uint64_t V = 0;
      bool Any = false;
      while (P < S.size() && S[P] != ';') {
        char C = S[P];
        unsigned Digit;
        if (isDigit(C))
          Digit = C - '0';
        else if (Hex && isHexDigit(C))
          Digit = llvm::hexDigitValue(C);
        else
          return fail(
              "An invalid character was found inside an entity reference.");
        V = std::min<uint64_t>(V * (Hex ? 16 : 10) + Digit, 0x110000);
        Any = true;
        ++P;
      }
      if (P >= S.size())
        return fail("A semi colon character was expected.");
      ++P;
      if (!Any || V == 0 || V > 0x10FFFF || (V >= 0xD800 && V <= 0xDFFF) ||
          (V < 0x20 && V != 9 && V != 10 && V != 13))
        return fail("Invalid unicode character.");
      appendUTF8(D, static_cast<uint32_t>(V));
      return true;
    }
    if (!isNameStart(S[P]))
      return fail("A name was started with an invalid character.");
    std::string Name = name();
    if (P >= S.size() || S[P] != ';')
      return fail("A semi colon character was expected.");
    ++P;
    if (Name == "amp")
      D += '&';
    else if (Name == "lt")
      D += '<';
    else if (Name == "gt")
      D += '>';
    else if (Name == "quot")
      D += '"';
    else if (Name == "apos")
      D += '\'';
    else
      return fail("Reference to undefined entity '" + Name + "'.");
    return true;
  }

  bool markup() {
    if (P + 1 < S.size() && S[P + 1] == '/')
      return endTag();
    if (P + 1 < S.size() && S[P + 1] == '?')
      return processingInstruction();
    if (P + 1 < S.size() && S[P + 1] == '!')
      return bang();
    ++P; // '<'
    if (P >= S.size() || isWS(S[P]))
      return fail("Whitespace is not allowed at this location.");
    if (!isNameStart(S[P]))
      return fail("A name was started with an invalid character.");
    std::string Name = name();
    emit("<" + Name);
    SmallVector<std::string, 4> Seen;
    while (true) {
      // The line break between two comment lines does not separate
      // attributes (cl: "Required white space was missing.").
      bool WS = false;
      while (P < S.size() && isWS(S[P])) {
        if (S[P] != '\n')
          WS = true;
        ++P;
      }
      if (P >= S.size())
        return fail("Unexpected end of input.");
      char C = S[P];
      if (C == '>') {
        ++P;
        emit(">");
        Stack.push_back(Name);
        return true;
      }
      if (C == '/') {
        ++P;
        if (P < S.size() && S[P] == '>') {
          ++P;
          emit("/>");
          if (Stack.empty())
            TopDone = true;
          return true;
        }
        if (P >= S.size() || isWS(S[P]))
          return fail("Whitespace is not allowed at this location.");
        return fail("The character '>' was expected.");
      }
      if (!isNameStart(C))
        return fail("A name was started with an invalid character.");
      if (!WS)
        return fail("Required white space was missing.");
      std::string Attr = name();
      skipWS();
      if (P >= S.size() || S[P] != '=')
        return fail("A name contained an invalid character.");
      ++P;
      skipWS();
      if (P >= S.size() || (S[P] != '"' && S[P] != '\''))
        return fail("A string literal was expected, but no opening quote "
                    "character was found.");
      char Q = S[P++];
      std::string V;
      while (true) {
        if (P >= S.size())
          return fail("A string literal was not closed.");
        char D = S[P];
        if (D == Q) {
          ++P;
          break;
        }
        if (D == '>')
          return fail("The character '>' was expected.");
        if (D == '<')
          return fail("A name was started with an invalid character.");
        if (D == '&') {
          if (!reference(V))
            return false;
          continue;
        }
        V += (D == '\n' || D == '\t' || D == '\r') ? ' ' : D;
        ++P;
      }
      if (llvm::is_contained(Seen, Attr))
        return fail("Duplicate attribute.");
      Seen.push_back(Attr);
      emit(" " + Attr + "=\"");
      if (Attr == "cref") {
        Out.push_back({V, true});
      } else {
        emit(escapeAttr(V));
      }
      emit("\"");
    }
  }

  bool endTag() {
    P += 2;
    if (P >= S.size() || isWS(S[P]))
      return fail("Whitespace is not allowed at this location.");
    if (!isNameStart(S[P]))
      return fail("A name was started with an invalid character.");
    std::string Name = name();
    skipWS();
    if (P >= S.size() || S[P] != '>')
      return fail("The character '>' was expected.");
    ++P;
    if (Stack.empty())
      return fail("End tag was not expected at this location.");
    if (Stack.back() != Name)
      return fail("End tag '" + Name + "' does not match the start tag '" +
                  Stack.back() + "'.");
    Stack.pop_back();
    emit("</" + Name + ">");
    if (Stack.empty())
      TopDone = true;
    return true;
  }

  bool processingInstruction() {
    P += 2;
    if (P >= S.size() || !isNameStart(S[P]))
      return fail("A name was started with an invalid character.");
    std::string Target = name();
    size_t E = S.find("?>", P);
    if (E == StringRef::npos)
      return fail("Unexpected end of input.");
    StringRef Raw = S.slice(P, E);
    StringRef Data = Raw.ltrim(" \t\r\n");
    if (!Data.empty() && Data.size() == Raw.size())
      return fail("Required white space was missing.");
    P = E + 2;
    emit(toCRLF("<?" + Target + (Data.empty() ? "" : " " + Data.str()) +
                "?>"));
    return true;
  }

  bool bang() {
    StringRef Rest = S.substr(P);
    if (Rest.starts_with("<!--")) {
      size_t E = S.find("-->", P + 4);
      if (E == StringRef::npos)
        return fail("Unexpected end of input.");
      emit(toCRLF(S.slice(P, E + 3)));
      P = E + 3;
      return true;
    }
    if (Rest.starts_with("<![CDATA[")) {
      // cl ends the section at the first '>' (a '>' inside one breaks it).
      size_t G = S.find('>', P + 9);
      if (G == StringRef::npos || !S.slice(P + 9, G).ends_with("]]"))
        return fail("A CDATA section was not closed.");
      emit(toCRLF(S.slice(P, G + 1)));
      P = G + 1;
      return true;
    }
    if (Rest.starts_with("<!DOCTYPE"))
      return fail("DTD is prohibited.");
    return fail("A name was started with an invalid character.");
  }
};

//===----------------------------------------------------------------------===//
// Member names
//===----------------------------------------------------------------------===//

class Namer {
  ASTContext &Ctx;

public:
  explicit Namer(ASTContext &Ctx) : Ctx(Ctx) {}

  std::string scope(const DeclContext *DC) {
    SmallVector<std::string, 4> Parts;
    for (; DC && !DC->isTranslationUnit(); DC = DC->getParent()) {
      if (const auto *NS = dyn_cast<NamespaceDecl>(DC)) {
        if (!NS->isAnonymousNamespace())
          Parts.push_back(NS->getName().str());
      } else if (const auto *TD = dyn_cast<TagDecl>(DC)) {
        Parts.push_back(tagName(TD));
      } else if (const auto *FD = dyn_cast<FunctionDecl>(DC)) {
        Parts.push_back(FD->getNameAsString());
      }
    }
    std::reverse(Parts.begin(), Parts.end());
    return llvm::join(Parts, ".");
  }

  std::string qualified(const DeclContext *DC, StringRef Leaf) {
    std::string S = scope(DC);
    if (!S.empty())
      S += '.';
    S += Leaf;
    return S;
  }

  std::string tagName(const TagDecl *TD) {
    std::string N = TD->getName().str();
    if (N.empty()) {
      if (const TypedefNameDecl *T = TD->getTypedefNameForAnonDecl())
        N = T->getName().str();
      else
        N = "<unnamed-tag>";
    }
    if (const auto *CTSD = dyn_cast<ClassTemplateSpecializationDecl>(TD)) {
      // An explicit specialization: {args}; any other one (also an
      // instantiated one): <args>.
      bool Spec = CTSD->getSpecializationKind() == TSK_ExplicitSpecialization;
      std::string A = templateArgs(CTSD->getTemplateArgs().asArray());
      N += Spec ? "{" + A + "}" : "<" + A + ">";
    }
    return N;
  }

  std::string typeName(const TagDecl *TD) {
    return qualified(TD->getDeclContext(), tagName(TD));
  }

  std::string templateArgs(ArrayRef<TemplateArgument> Args) {
    SmallVector<std::string, 4> Parts;
    for (const TemplateArgument &A : Args) {
      switch (A.getKind()) {
      case TemplateArgument::Pack:
        if (!A.pack_elements().empty())
          Parts.push_back(templateArgs(A.pack_elements()));
        break;
      case TemplateArgument::Type:
        Parts.push_back(type(A.getAsType()));
        break;
      case TemplateArgument::Integral: {
        // true/false, an enumerator (scoped: E::x), else 64-bit hex.
        llvm::APSInt V = A.getAsIntegral();
        QualType IT = A.getIntegralType();
        if (IT->isBooleanType()) {
          Parts.push_back(V.getBoolValue() ? "true" : "false");
          break;
        }
        if (const auto *ED = IT->getAsEnumDecl()) {
          std::string Name;
          for (const EnumConstantDecl *EC : ED->enumerators())
            if (llvm::APSInt::isSameValue(EC->getInitVal(), V)) {
              Name = EC->getName().str();
              break;
            }
          if (!Name.empty()) {
            Parts.push_back(ED->isScoped() ? typeName(ED) + "::" + Name
                                           : Name);
            break;
          }
        }
        uint64_t U = V.isSigned() ? static_cast<uint64_t>(V.getExtValue())
                                  : V.getZExtValue();
        Parts.push_back("0x" + llvm::utohexstr(U, /*LowerCase=*/true));
        break;
      }
      case TemplateArgument::Template:
        if (const TemplateDecl *T =
                A.getAsTemplate().getAsTemplateDecl())
          Parts.push_back(qualified(T->getDeclContext(), T->getName()));
        break;
      default:
        Parts.push_back("<unknown type>");
        break;
      }
    }
    return llvm::join(Parts, ",");
  }

  static StringRef builtin(const BuiltinType *BT) {
    switch (BT->getKind()) {
    case BuiltinType::Bool: return "System.Boolean";
    case BuiltinType::Char_S:
    case BuiltinType::Char_U:
      return "System.SByte!System.Runtime.CompilerServices."
             "IsSignUnspecifiedByte";
    case BuiltinType::SChar: return "System.SByte";
    case BuiltinType::UChar:
    case BuiltinType::Char8: return "System.Byte";
    case BuiltinType::Short: return "System.Int16";
    case BuiltinType::UShort: return "System.UInt16";
    case BuiltinType::Int: return "System.Int32";
    case BuiltinType::UInt: return "System.UInt32";
    case BuiltinType::Long:
      return "System.Int32!System.Runtime.CompilerServices.IsLong";
    case BuiltinType::ULong:
      return "System.UInt32!System.Runtime.CompilerServices.IsLong";
    case BuiltinType::LongLong: return "System.Int64";
    case BuiltinType::ULongLong: return "System.UInt64";
    case BuiltinType::Float: return "System.Single";
    case BuiltinType::Double: return "System.Double";
    case BuiltinType::LongDouble:
      return "System.Double!System.Runtime.CompilerServices.IsLong";
    case BuiltinType::WChar_S:
    case BuiltinType::WChar_U:
    case BuiltinType::Char16: return "System.Char";
    case BuiltinType::Char32: return "System.UInt32";
    case BuiltinType::Void: return "System.Void";
    default: return "<unknown type>";
    }
  }

  std::string paramList(ArrayRef<QualType> Params, bool Variadic) {
    if (Params.empty() && !Variadic)
      return "";
    SmallVector<std::string, 4> Parts;
    for (QualType T : Params)
      Parts.push_back(type(T));
    if (Variadic)
      Parts.push_back("BTEllipsis");
    return "(" + llvm::join(Parts, ",") + ")";
  }

  std::string functionType(const FunctionType *FT) {
    std::string S = "=FUNC:" + type(FT->getReturnType());
    if (const auto *FPT = dyn_cast<FunctionProtoType>(FT))
      S += paramList(FPT->getParamTypes(), FPT->isVariadic());
    return S;
  }

  static std::string dim(const ArrayType *A) {
    if (const auto *CA = dyn_cast<ConstantArrayType>(A))
      return "[N" + llvm::utostr(CA->getZExtSize()) + "]";
    return "[]";
  }

  // int (*)[3][4]: System.Int32((*)[N3])[N4].
  std::string pointerTo(QualType Pointee, StringRef Mark) {
    Pointee = Pointee.getCanonicalType();
    if (const ArrayType *A = Ctx.getAsArrayType(Pointee)) {
      std::string D = "(" + Mark.str() + ")";
      while (true) {
        QualType E = A->getElementType();
        const ArrayType *Next = Ctx.getAsArrayType(E);
        if (!Next)
          return type(E) + D + dim(A);
        D = "(" + D + dim(A) + ")";
        A = Next;
      }
    }
    return type(Pointee) + Mark.str();
  }

  std::string type(QualType T) {
    T = T.getCanonicalType();
    std::string Q;
    if (T.isVolatileQualified())
      Q += "|System.Runtime.CompilerServices.IsVolatile";
    if (T.isConstQualified())
      Q += "!System.Runtime.CompilerServices.IsConst";
    const Type *Ty = T.getTypePtr();
    if (const auto *BT = dyn_cast<BuiltinType>(Ty))
      return builtin(BT).str() + Q;
    if (const auto *PT = dyn_cast<PointerType>(Ty)) {
      // A function pointer: =FUNC:..., qualifiers dropped.
      if (const auto *FT = PT->getPointeeType()->getAs<FunctionType>())
        return functionType(FT);
      return pointerTo(PT->getPointeeType(), "*") + Q;
    }
    if (const auto *RT = dyn_cast<ReferenceType>(Ty)) {
      // A function reference: &(params), the return type left out.
      if (const auto *FPT =
              RT->getPointeeType()->getAs<FunctionProtoType>())
        return "&" + paramList(FPT->getParamTypes(), FPT->isVariadic());
    }
    if (const auto *RT = dyn_cast<ReferenceType>(Ty))
      return pointerTo(RT->getPointeeType(),
                       "*!System.Runtime.CompilerServices."
                       "IsImplicitlyDereferenced");
    if (const auto *MPT = dyn_cast<MemberPointerType>(Ty)) {
      std::string Cls;
      if (const CXXRecordDecl *RD = MPT->getMostRecentCXXRecordDecl())
        Cls = typeName(RD);
      QualType Pointee = MPT->getPointeeType().getCanonicalType();
      // The return type is left out: " C::*(System.Int32)".
      if (const auto *FPT = Pointee->getAs<FunctionProtoType>())
        return " " + Cls + "::*" +
               paramList(FPT->getParamTypes(), FPT->isVariadic()) + Q;
      return type(Pointee) + " " + Cls + "::*" + Q;
    }
    if (const auto *FT = dyn_cast<FunctionType>(Ty))
      return functionType(FT);
    if (const ArrayType *AT = Ctx.getAsArrayType(T))
      return type(AT->getElementType()) + dim(AT);
    if (const TagDecl *TD = Ty->getAsTagDecl())
      return typeName(TD) + Q;
    return "<unknown type>";
  }

  static StringRef operatorName(const FunctionDecl *FD) {
    unsigned Arity = FD->getNumParams();
    if (const auto *MD = dyn_cast<CXXMethodDecl>(FD))
      if (MD->isInstance())
        ++Arity;
    bool Unary = Arity == 1;
    switch (FD->getOverloadedOperator()) {
    case OO_New: return "new";
    case OO_Delete: return "delete";
    case OO_Array_New: return "new[]";
    case OO_Array_Delete: return "delete[]";
    case OO_Plus: return Unary ? "op_UnaryPlus" : "op_Addition";
    case OO_Minus: return Unary ? "op_UnaryNegation" : "op_Subtraction";
    case OO_Star: return Unary ? "op_PointerDereference" : "op_Multiply";
    case OO_Slash: return "op_Division";
    case OO_Percent: return "op_Modulus";
    case OO_Caret: return "op_ExclusiveOr";
    case OO_Amp: return Unary ? "op_AddressOf" : "op_BitwiseAnd";
    case OO_Pipe: return "op_BitwiseOr";
    case OO_Tilde: return "op_OnesComplement";
    case OO_Exclaim: return "op_LogicalNot";
    case OO_Equal: return "op_Assign";
    case OO_Less: return "op_LessThan";
    case OO_Greater: return "op_GreaterThan";
    case OO_PlusEqual: return "op_AdditionAssignment";
    case OO_MinusEqual: return "op_SubtractionAssignment";
    case OO_StarEqual: return "op_MultiplicationAssignment";
    case OO_SlashEqual: return "op_DivisionAssignment";
    case OO_PercentEqual: return "op_ModulusAssignment";
    case OO_CaretEqual: return "op_ExclusiveOrAssignment";
    case OO_AmpEqual: return "op_BitwiseAndAssignment";
    case OO_PipeEqual: return "op_BitwiseOrAssignment";
    case OO_LessLess: return "op_LeftShift";
    case OO_GreaterGreater: return "op_RightShift";
    case OO_LessLessEqual: return "op_LeftShiftAssignment";
    case OO_GreaterGreaterEqual: return "op_RightShiftAssignment";
    case OO_EqualEqual: return "op_Equality";
    case OO_ExclaimEqual: return "op_Inequality";
    case OO_LessEqual: return "op_LessThanOrEqual";
    case OO_GreaterEqual: return "op_GreaterThanOrEqual";
    case OO_AmpAmp: return "op_LogicalAnd";
    case OO_PipePipe: return "op_LogicalOr";
    case OO_PlusPlus: return "op_Increment";
    case OO_MinusMinus: return "op_Decrement";
    case OO_Comma: return "op_Comma";
    case OO_ArrowStar: return "->*";
    case OO_Arrow: return "op_MemberSelection";
    case OO_Call: return "op_FunctionCall";
    case OO_Subscript: return "op_Subscript";
    case OO_Spaceship: return "<=>";
    default: return StringRef();
    }
  }

  std::string functionLeaf(const FunctionDecl *FD) {
    if (isa<CXXConstructorDecl>(FD))
      return "#ctor";
    if (isa<CXXDestructorDecl>(FD))
      return "Dispose";
    if (const auto *CD = dyn_cast<CXXConversionDecl>(FD))
      return (CD->isExplicit() ? "op_Explicit~" : "op_Implicit~") +
             type(CD->getConversionType());
    StringRef Op = operatorName(FD);
    if (!Op.empty())
      return Op.str();
    return FD->getNameAsString();
  }

  /// The cl member id ("M:N.C.f(System.Int32)"), or "" for a kind cl does
  /// not name.
  std::string id(const NamedDecl *D) {
    if (const auto *FD = dyn_cast<FunctionDecl>(D)) {
      SmallVector<QualType, 4> Params;
      for (const ParmVarDecl *P : FD->parameters())
        Params.push_back(P->getType());
      return "M:" + qualified(FD->getDeclContext(), functionLeaf(FD)) +
             paramList(Params, FD->isVariadic());
    }
    if (const auto *TD = dyn_cast<TagDecl>(D))
      return "T:" + typeName(TD);
    // Enumerators are not qualified, not even by their enum.
    if (const auto *EC = dyn_cast<EnumConstantDecl>(D))
      return "F:" + EC->getName().str();
    if (const auto *IFD = dyn_cast<IndirectFieldDecl>(D))
      if (const FieldDecl *F = IFD->getAnonField())
        return "F:" + qualified(F->getDeclContext(), F->getName());
    if (isa<FieldDecl, VarDecl>(D))
      return "F:" + qualified(D->getDeclContext(), D->getName());
    if (isa<TypedefNameDecl>(D))
      return "D:" + qualified(D->getDeclContext(), D->getName());
    if (isa<NamespaceDecl>(D))
      return "N:" + qualified(D->getDeclContext(), D->getName());
    if (isa<MSPropertyDecl>(D))
      return "P:" + qualified(D->getDeclContext(), D->getName());
    return "";
  }
};

//===----------------------------------------------------------------------===//
// The consumer
//===----------------------------------------------------------------------===//

enum class Act { Emit, Warn, Silent, Pass };
/// Normal: namespace and class scope; Anon: in an anonymous namespace, struct
/// or union; Template: in a template; Local: in a function body; LocalClass:
/// in a class defined in a function body.
enum class Mode { Normal, Anon, Template, Local, LocalClass };

struct Event {
  const Decl *D;         // the declaration (for a friend: the friend decl)
  const NamedDecl *Named; // what the entry names
  SourceLocation Loc;
  Act A;
  bool Multi = false; // one of several declarators (cl: decl="false")
  SmallVector<unsigned, 1> Pieces;
  bool DeclTrue = false;      // explicit instantiation: decl="true"
  SourceLocation SwallowEnd;  // explicit specialization: its body's comments
};

/// A place in a function body where a pending comment is discarded.
/// In a template body: TplDecl discards a pending comment with C4634,
/// TplStmt drops it silently.
enum class PointKind { Event, Stmt, BlockEnd, BodyEnd, TplDecl, TplStmt };
struct Point {
  SourceLocation Loc;
  PointKind K;
  unsigned Index; // the event or the body
};
struct BodyInfo {
  bool Template = false;
};

/// A cross reference candidate.
struct CrefCand {
  std::string Id;  // M:..., T:...
  std::string Sig; // cl's spelling in the C4641 notes
  SmallVector<SmallVector<std::string, 2>, 4> Params; // spellings, no blanks
  bool IsFunction = false;
};

class MSXmlDocConsumer : public ASTConsumer {
  CompilerInstance &CI;
  std::string OutFile;
  std::shared_ptr<std::vector<SourceRange>> Skipped;
  std::shared_ptr<std::vector<FileID>> Files;
  ASTContext *Ctx = nullptr;
  std::vector<Event> Events;
  std::vector<Point> Points;
  std::vector<BodyInfo> Bodies;
  SmallVector<unsigned, 4> BodyStack;
  bool InTemplateBody = false;

public:
  MSXmlDocConsumer(CompilerInstance &CI, StringRef OutFile,
                   std::shared_ptr<std::vector<SourceRange>> Skipped,
                   std::shared_ptr<std::vector<FileID>> Files)
      : CI(CI), OutFile(OutFile), Skipped(std::move(Skipped)),
        Files(std::move(Files)) {}

  void Initialize(ASTContext &C) override { Ctx = &C; }

  void HandleTranslationUnit(ASTContext &C) override;

private:
  SourceManager &SM() { return Ctx->getSourceManager(); }

  bool before(SourceLocation A, SourceLocation B) {
    return A != B && SM().isBeforeInTranslationUnit(A, B);
  }

  int add(const Decl *D, const NamedDecl *Named, SourceLocation Begin,
          Act A) {
    SourceLocation L = SM().getExpansionLoc(Begin);
    if (L.isInvalid() || !SM().getFileEntryRefForID(SM().getFileID(L)))
      return -1;
    Events.push_back({D, Named, L, A, false, {}, false, SourceLocation()});
    return static_cast<int>(Events.size() - 1);
  }
  int add(const NamedDecl *D, Act A) { return add(D, D, D->getBeginLoc(), A); }

  void addPoint(SourceLocation L, PointKind K, unsigned Index = 0) {
    if (InTemplateBody && (K == PointKind::Stmt || K == PointKind::BlockEnd))
      K = PointKind::TplStmt;
    L = SM().getExpansionLoc(L);
    if (L.isValid())
      Points.push_back({L, K, Index});
  }

  void visitContext(const DeclContext *DC, Mode M);
  int visit(const Decl *D, Mode M);
  Act functionAct(const FunctionDecl *F, Mode M);
  void walkBody(const FunctionDecl *F, bool Template);
  bool scanLateBody(const FunctionDecl *F, unsigned B);
  void walkStmt(const Stmt *S);
  void walkExpr(const Stmt *E);
  void emitEntry(Event &E, const std::vector<DocPiece> &Pieces,
                 Namer &Names, std::string &Out);
  std::string resolveCref(StringRef Raw, const NamedDecl *Target,
                          SourceLocation CLoc, Namer &Names,
                          bool &AmbiguityReported);
  SmallVector<const NamedDecl *, 4> lookupIn(const DeclContext *DC,
                                             StringRef Name,
                                             SourceLocation CLoc);
  bool visibleBefore(const Decl *D, SourceLocation L);
  std::string clType(QualType T);
  std::string clSig(const FunctionDecl *FD);
  CrefCand candidate(const NamedDecl *ND, Namer &Names);
  void constructors(const CXXRecordDecl *RD, SourceLocation CLoc,
                    Namer &Names, SmallVectorImpl<CrefCand> &Out);
};

/// Whether \p VD has an initializer of its own (not a default construction).
static bool hasRealInit(const VarDecl *VD) {
  const Expr *I = VD->getInit();
  if (!I)
    return false;
  if (const auto *CE = dyn_cast<CXXConstructExpr>(I->IgnoreImplicit()))
    if (CE->getNumArgs() == 0 && !CE->isListInitialization() &&
        VD->getInitStyle() == VarDecl::CInit)
      return false;
  return true;
}

Act MSXmlDocConsumer::functionAct(const FunctionDecl *F, Mode M) {
  if (M == Mode::Template)
    return Act::Silent;
  // A comment before "= default" stays for the next declaration.
  if (F->isExplicitlyDefaulted())
    return Act::Pass;
  if (M == Mode::Local)
    return Act::Silent;
  if (M == Mode::Anon || M == Mode::LocalClass)
    return Act::Warn;
  if (isa<CXXDeductionGuideDecl>(F) ||
      F->getTemplatedKind() == FunctionDecl::TK_FunctionTemplateSpecialization)
    return Act::Silent;
  return Act::Emit;
}

void MSXmlDocConsumer::walkExpr(const Stmt *E) {
  if (!E || isa<BlockExpr>(E))
    return;
  if (const auto *L = dyn_cast<LambdaExpr>(E)) {
    // The end of the lambda's body discards a comment as the end of a block
    // does (and keeps the enclosing body's state).
    if (const auto *CS = dyn_cast_or_null<CompoundStmt>(L->getBody())) {
      for (const Stmt *S : CS->body())
        walkStmt(S);
      addPoint(CS->getRBracLoc(), PointKind::BlockEnd);
    }
    return;
  }
  for (const Stmt *C : E->children())
    walkExpr(C);
}

void MSXmlDocConsumer::walkStmt(const Stmt *S) {
  if (!S || isa<NullStmt>(S))
    return;
  if (const auto *DS = dyn_cast<DeclStmt>(S)) {
    // A local variable without an initializer is an event; one with an
    // initializer is a statement.
    bool Init = false;
    for (const Decl *D : DS->decls())
      if (const auto *VD = dyn_cast<VarDecl>(D))
        Init |= hasRealInit(VD);
    // (In a template body every local is a declaration.)
    if (Init && !InTemplateBody)
      addPoint(DS->getBeginLoc(), PointKind::Stmt);
    for (const Decl *D : DS->decls())
      if (const auto *VD = dyn_cast<VarDecl>(D))
        walkExpr(VD->getInit());
    return;
  }
  if (const auto *CS = dyn_cast<CompoundStmt>(S)) {
    addPoint(CS->getLBracLoc(), PointKind::Stmt);
    for (const Stmt *C : CS->body())
      walkStmt(C);
    addPoint(CS->getRBracLoc(), PointKind::BlockEnd);
    return;
  }
  addPoint(S->getBeginLoc(), PointKind::Stmt);
  if (isa<Expr>(S)) {
    walkExpr(S);
    return;
  }
  for (const Stmt *C : S->children()) {
    if (!C)
      continue;
    if (isa<Expr>(C))
      walkExpr(C);
    else
      walkStmt(C);
  }
}

void MSXmlDocConsumer::walkBody(const FunctionDecl *F, bool Template) {
  const auto *CS = dyn_cast_or_null<CompoundStmt>(F->getBody());
  if (!CS) {
    // A template body parsed late (clang-cl): its tokens.
    if (Template && F->isLateTemplateParsed()) {
      unsigned B = static_cast<unsigned>(Bodies.size());
      Bodies.push_back({});
      Bodies[B].Template = true;
      if (!scanLateBody(F, B))
        addPoint(F->getEndLoc(), PointKind::BodyEnd, B);
    }
    return;
  }
  unsigned B = static_cast<unsigned>(Bodies.size());
  Bodies.push_back({});
  Bodies[B].Template = Template;
  // A template body: only its declarations count.
  bool SavedInTemplate = InTemplateBody;
  InTemplateBody = Template;
  BodyStack.push_back(B);
  for (const Stmt *S : CS->body())
    walkStmt(S);
  BodyStack.pop_back();
  InTemplateBody = SavedInTemplate;
  addPoint(CS->getRBracLoc(), PointKind::BodyEnd, B);
}

/// Whether the statement at T[I] of a late-parsed body declares something.
static bool startsDecl(const CachedTokens &T, size_t I) {
  const Token &K = T[I];
  if (K.isOneOf(tok::kw_bool, tok::kw_char, tok::kw_wchar_t, tok::kw_char8_t,
                tok::kw_char16_t, tok::kw_char32_t, tok::kw_short, tok::kw_int,
                tok::kw_long, tok::kw_signed, tok::kw_unsigned, tok::kw_float,
                tok::kw_double, tok::kw_void, tok::kw_auto, tok::kw___int64) ||
      K.isOneOf(tok::kw_const, tok::kw_volatile, tok::kw_static,
                tok::kw_struct, tok::kw_class, tok::kw_union, tok::kw_enum,
                tok::kw_typedef, tok::kw_using, tok::kw_constexpr,
                tok::kw_register, tok::kw_thread_local, tok::kw_extern,
                tok::kw_typename, tok::kw_decltype))
    return true;
  if (!K.is(tok::identifier) || I + 1 >= T.size())
    return false;
  // T x; T *x = ...; T &x = ...;
  if (T[I + 1].is(tok::identifier))
    return true;
  return T[I + 1].isOneOf(tok::star, tok::amp) && I + 3 < T.size() &&
         T[I + 2].is(tok::identifier) &&
         T[I + 3].isOneOf(tok::semi, tok::equal, tok::comma);
}

/// A template body clang-cl has not parsed: the statements of its stored
/// tokens (a declaration: C4634 for the comment before it; anything else
/// drops it) and its closing brace.
bool MSXmlDocConsumer::scanLateBody(const FunctionDecl *F, unsigned B) {
  if (!CI.hasSema())
    return false;
  auto &Map = CI.getSema().LateParsedTemplateMap;
  auto It = Map.find(F);
  if (It == Map.end() || !It->second)
    return false;
  const CachedTokens &T = It->second->Toks;
  // The body's brace: after the parameters, a constructor initializer or try.
  size_t I = 0;
  int Paren = 0;
  for (; I != T.size(); ++I) {
    const Token &K = T[I];
    if (K.isOneOf(tok::l_paren, tok::l_square))
      ++Paren;
    else if (K.isOneOf(tok::r_paren, tok::r_square))
      --Paren;
    else if (K.is(tok::l_brace) && Paren == 0 &&
             (I == 0 || T[I - 1].isOneOf(tok::r_paren, tok::r_brace,
                                         tok::kw_try)))
      break;
  }
  int Depth = 0;
  Paren = 0;
  bool Start = false;
  for (; I != T.size(); ++I) {
    const Token &K = T[I];
    if (K.is(tok::eof))
      break;
    if (Paren == 0 && Start &&
        !K.isOneOf(tok::r_brace, tok::semi, tok::l_brace))
      addPoint(K.getLocation(), startsDecl(T, I) ? PointKind::TplDecl
                                                 : PointKind::TplStmt);
    Start = false;
    if (K.isOneOf(tok::l_paren, tok::l_square)) {
      ++Paren;
    } else if (K.isOneOf(tok::r_paren, tok::r_square)) {
      --Paren;
    } else if (Paren == 0 && K.is(tok::l_brace)) {
      ++Depth;
      Start = true;
    } else if (Paren == 0 && K.is(tok::r_brace)) {
      if (--Depth == 0) {
        addPoint(K.getLocation(), PointKind::BodyEnd, B);
        return true;
      }
      Start = true;
    } else if (Paren == 0 && K.is(tok::semi)) {
      Start = true;
    }
  }
  return false;
}

int MSXmlDocConsumer::visit(const Decl *D, Mode M) {
  if (D->isImplicit())
    return -1;
  bool Quiet = M == Mode::Template;
  bool InBody = M == Mode::Local || M == Mode::LocalClass;
  if (isa<LinkageSpecDecl, ExportDecl>(D)) {
    visitContext(cast<DeclContext>(D), M);
    return -1;
  }
  if (const auto *NS = dyn_cast<NamespaceDecl>(D)) {
    int I = add(NS, M == Mode::Template ? Act::Silent : Act::Warn);
    visitContext(NS, M == Mode::Normal && NS->isAnonymousNamespace()
                         ? Mode::Anon
                         : M);
    return I;
  }
  if (const auto *TD = dyn_cast<TemplateDecl>(D)) {
    // Templates and member templates: C4634.
    int I = add(TD, Quiet ? Act::Silent : Act::Warn);
    if (const NamedDecl *Pat = TD->getTemplatedDecl()) {
      if (const auto *PF = dyn_cast<FunctionDecl>(Pat))
        if (PF->doesThisDeclarationHaveABody())
          walkBody(PF, /*Template=*/true);
      if (const auto *PDC = dyn_cast<DeclContext>(Pat))
        visitContext(PDC, Mode::Template);
    }
    return I;
  }
  if (isa<ClassTemplatePartialSpecializationDecl,
          VarTemplatePartialSpecializationDecl>(D)) {
    int I = add(cast<NamedDecl>(D), Quiet ? Act::Silent : Act::Warn);
    if (const auto *DC = dyn_cast<DeclContext>(D))
      visitContext(DC, Mode::Template);
    return I;
  }
  if (const auto *FrD = dyn_cast<FriendDecl>(D)) {
    const NamedDecl *ND = FrD->getFriendDecl();
    if (const auto *F = dyn_cast_or_null<FunctionDecl>(ND))
      return add(FrD, F, FrD->getBeginLoc(), functionAct(F, M));
    if (ND && isa<FunctionTemplateDecl>(ND))
      return add(FrD, ND, FrD->getBeginLoc(),
                 Quiet ? Act::Silent : Act::Warn);
    return add(FrD, ND, FrD->getBeginLoc(), Act::Silent);
  }
  if (const auto *F = dyn_cast<FunctionDecl>(D)) {
    int I = add(F, functionAct(F, M));
    if (F->doesThisDeclarationHaveABody()) {
      walkBody(F, M == Mode::Template);
      visitContext(F, M == Mode::Template ? Mode::Template : Mode::Local);
    }
    return I;
  }
  if (const auto *TD = dyn_cast<TagDecl>(D)) {
    if (const auto *RD = dyn_cast<CXXRecordDecl>(TD))
      if (RD->isLambda())
        return -1;
    if (const auto *CTSD = dyn_cast<ClassTemplateSpecializationDecl>(TD)) {
      // An explicit specialization takes every comment of its body (its
      // members get none); an explicit instantiation is decl="true".
      TemplateSpecializationKind K = CTSD->getSpecializationKind();
      bool Spec = K == TSK_ExplicitSpecialization;
      bool Inst = K == TSK_ExplicitInstantiationDefinition ||
                  K == TSK_ExplicitInstantiationDeclaration;
      Act A = Quiet || !(Spec || Inst) ? Act::Silent
              : M == Mode::Anon        ? Act::Warn
                                       : Act::Emit;
      int I = add(CTSD, A);
      if (I >= 0) {
        Events[I].DeclTrue = Inst;
        if (Spec && CTSD->isThisDeclarationADefinition() &&
            CTSD->getBraceRange().getEnd().isValid())
          Events[I].SwallowEnd =
              SM().getExpansionLoc(CTSD->getBraceRange().getEnd());
      }
      return I;
    }
    // An anonymous struct or union (also one named by a typedef): C4634,
    // and for its members. A local class: C4634, its fields documented.
    bool Anonymous = TD->getName().empty();
    Act A = Quiet                                    ? Act::Silent
            : InBody || M == Mode::Anon || Anonymous ? Act::Warn
                                                     : Act::Emit;
    int I = add(TD, A);
    if (TD->isThisDeclarationADefinition())
      visitContext(TD, InBody ? Mode::LocalClass
                       : Anonymous && M == Mode::Normal ? Mode::Anon
                                                        : M);
    return I;
  }
  if (const auto *VD = dyn_cast<VarDecl>(D)) {
    if (isa<ParmVarDecl>(VD))
      return -1;
    Act A = Act::Emit;
    const CXXRecordDecl *RD = VD->getType()->getAsCXXRecordDecl();
    if (VD->isLocalVarDecl() || M == Mode::Local)
      // An initialized local is a statement (walkStmt); in a template body
      // every local is a declaration.
      A = M != Mode::Template && hasRealInit(VD) ? Act::Pass : Act::Warn;
    else if (M == Mode::Template)
      A = Act::Silent;
    else if (M == Mode::Anon || M == Mode::LocalClass)
      A = Act::Warn;
    else if (VD->isStaticDataMember() && VD->isOutOfLine())
      A = Act::Warn; // int S::x = 0;
    else if (isa<DecompositionDecl>(VD) ||
             isa<VarTemplateSpecializationDecl>(VD))
      A = Act::Silent;
    else if (!VD->isStaticDataMember() && VD->hasInit() &&
             Ctx->getBaseElementType(VD->getType()).isConstQualified())
      // A defined constant outside a class (constexpr, const, also extern
      // const with an initializer): C4634; a static member is documented.
      A = Act::Warn;
    else if (RD && RD->isLambda())
      A = Act::Warn;
    return add(VD, A);
  }
  if (const auto *FD = dyn_cast<FieldDecl>(D)) {
    Act A = Quiet                      ? Act::Silent
            : M == Mode::Anon          ? Act::Warn
            : FD->isUnnamedBitField() ? Act::Silent
                                       : Act::Emit;
    return add(FD, A);
  }
  if (const auto *PD = dyn_cast<MSPropertyDecl>(D))
    return add(PD, Quiet ? Act::Silent
                         : M == Mode::Anon ? Act::Warn : Act::Emit);
  if (const auto *EC = dyn_cast<EnumConstantDecl>(D))
    return add(EC, Quiet                            ? Act::Silent
                   : M == Mode::Anon || InBody ? Act::Warn
                                                    : Act::Emit);
  if (const auto *TA = dyn_cast<TypeAliasDecl>(D))
    return add(TA, Quiet ? Act::Silent : Act::Warn);
  if (const auto *TD = dyn_cast<TypedefDecl>(D)) {
    // typedef struct { ... } T;: C4634; a local typedef too.
    const TagDecl *Tag = TD->getUnderlyingType()->getAsTagDecl();
    bool OfAnon = Tag && Tag->getTypedefNameForAnonDecl() == TD;
    return add(TD, Quiet                                 ? Act::Silent
                   : M == Mode::Anon || OfAnon || InBody ? Act::Warn
                                                         : Act::Emit);
  }
  if (isa<UsingDirectiveDecl, UsingDecl, NamespaceAliasDecl,
          UsingEnumDecl>(D))
    return add(cast<NamedDecl>(D), Act::Silent);
  if (isa<StaticAssertDecl>(D))
    return add(D, nullptr, D->getBeginLoc(), Act::Silent);
  return -1;
}

void MSXmlDocConsumer::visitContext(const DeclContext *DC, Mode M) {
  int Prev = -1;
  for (const Decl *D : DC->decls()) {
    int I = visit(D, M);
    // void a(), b(); and int x, y; share their start: only the first gets
    // the comment, and a function there is not decl="true".
    if (I >= 0 && isa<DeclaratorDecl>(D)) {
      if (Prev >= 0 && Events[Prev].Loc == Events[I].Loc)
        Events[Prev].Multi = true;
      Prev = I;
    } else if (I >= 0) {
      Prev = -1;
    }
  }
}

bool MSXmlDocConsumer::visibleBefore(const Decl *D, SourceLocation L) {
  for (const Decl *R : D->redecls()) {
    SourceLocation RL = SM().getExpansionLoc(R->getLocation());
    if (RL.isValid() && before(RL, L))
      return true;
  }
  return false;
}

SmallVector<const NamedDecl *, 4>
MSXmlDocConsumer::lookupIn(const DeclContext *DC, StringRef Name,
                           SourceLocation CLoc) {
  SmallVector<const NamedDecl *, 4> R;
  DeclarationName DN(&Ctx->Idents.get(Name));
  for (const NamedDecl *ND : DC->lookup(DN)) {
    const NamedDecl *T = ND;
    if (const auto *US = dyn_cast<UsingShadowDecl>(ND))
      T = US->getTargetDecl();
    if (!visibleBefore(ND, CLoc))
      continue;
    if (!isa<FunctionDecl, TagDecl, FieldDecl, VarDecl, EnumConstantDecl,
             TypedefNameDecl, NamespaceDecl, IndirectFieldDecl>(T))
      continue;
    if (const auto *RD = dyn_cast<CXXRecordDecl>(T))
      if (RD->isInjectedClassName())
        continue;
    if (!llvm::is_contained(R, T))
      R.push_back(T);
  }
  return R;
}

/// cl's spelling of a type in a C4641 note: "unsigned __int64", "float &",
/// "const ns::C &".
std::string MSXmlDocConsumer::clType(QualType T) {
  T = T.getCanonicalType();
  PrintingPolicy P(Ctx->getLangOpts());
  P.SuppressTagKeyword = true;
  P.Bool = true;
  if (const auto *RT = T->getAs<ReferenceType>())
    return clType(RT->getPointeeType()) +
           (isa<RValueReferenceType>(RT) ? " &&" : " &");
  if (const auto *PT = T->getAs<PointerType>())
    if (!PT->getPointeeType()->isFunctionType()) {
      std::string S = clType(PT->getPointeeType());
      S += S.back() == '*' ? "*" : " *";
      if (T.isConstQualified())
        S += " const";
      if (T.isVolatileQualified())
        S += " volatile";
      return S;
    }
  std::string Q;
  if (T.isConstQualified())
    Q += "const ";
  if (T.isVolatileQualified())
    Q += "volatile ";
  if (const TagDecl *TD = T->getAsTagDecl())
    if (!isa<ClassTemplateSpecializationDecl>(TD))
      return Q + TD->getQualifiedNameAsString();
  std::string S = T.getUnqualifiedType().getAsString(P);
  auto Replace = [&](StringRef From, StringRef To) {
    for (size_t K = S.find(From); K != std::string::npos;
         K = S.find(From, K + To.size()))
      S.replace(K, From.size(), To.str());
  };
  Replace("unsigned long long", "unsigned __int64");
  Replace(" long long", " __int64");
  if (StringRef(S).starts_with("long long"))
    S.replace(0, 9, "__int64");
  return Q + S;
}

/// cl's spelling of a function in a C4641 note:
/// "void Base::ov(unsigned __int64,float &) const", "ns::C::C(void)".
std::string MSXmlDocConsumer::clSig(const FunctionDecl *FD) {
  std::string S;
  if (!isa<CXXConstructorDecl, CXXDestructorDecl, CXXConversionDecl>(FD))
    S = clType(FD->getReturnType()) + " ";
  S += FD->getQualifiedNameAsString();
  S += '(';
  for (unsigned I = 0; I != FD->getNumParams(); ++I) {
    if (I)
      S += ',';
    S += clType(FD->getParamDecl(I)->getType());
  }
  if (FD->isVariadic())
    S += FD->getNumParams() ? ",..." : "...";
  else if (!FD->getNumParams())
    S += "void";
  S += ')';
  if (const auto *MD = dyn_cast<CXXMethodDecl>(FD))
    if (MD->isConst())
      S += " const";
  return S;
}

static std::string noBlanks(StringRef S) {
  std::string R;
  for (char C : S)
    if (!isWhitespace(C))
      R += C;
  return R;
}

CrefCand MSXmlDocConsumer::candidate(const NamedDecl *ND, Namer &Names) {
  CrefCand C;
  C.Id = Names.id(ND);
  if (const auto *FD = dyn_cast<FunctionDecl>(ND)) {
    C.IsFunction = true;
    C.Sig = clSig(FD);
    PrintingPolicy P(Ctx->getLangOpts());
    P.SuppressTagKeyword = true;
    P.Bool = true;
    for (const ParmVarDecl *PD : FD->parameters())
      C.Params.push_back({noBlanks(clType(PD->getType())),
                          noBlanks(PD->getType().getAsString(P))});
  } else {
    C.Sig = ND->getQualifiedNameAsString();
  }
  return C;
}

/// The constructors a cref "C::C" may name: the declared ones, then the
/// implicit default, copy and move constructors (cl lists them all).
void MSXmlDocConsumer::constructors(const CXXRecordDecl *RD,
                                    SourceLocation CLoc, Namer &Names,
                                    SmallVectorImpl<CrefCand> &Out) {
  for (const CXXConstructorDecl *CD : RD->ctors())
    if (!CD->isImplicit() && visibleBefore(CD, CLoc))
      Out.push_back(candidate(CD, Names));
  std::string QName = RD->getQualifiedNameAsString();
  std::string Name = RD->getNameAsString();
  std::string Head = QName + "::" + Name + "(";
  QualType RT = Ctx->getCanonicalTagType(RD);
  auto Implicit = [&](QualType PT, StringRef Spelled, StringRef Short) {
    CrefCand C;
    C.IsFunction = true;
    SmallVector<QualType, 1> PTs;
    if (!PT.isNull()) {
      PTs.push_back(PT);
      C.Params.push_back({noBlanks(Spelled), noBlanks(Short)});
    }
    C.Id = "M:" + Names.qualified(RD, "#ctor") + Names.paramList(PTs, false);
    C.Sig = Head + (PT.isNull() ? std::string("void") : Spelled.str()) + ")";
    Out.push_back(std::move(C));
  };
  if (!RD->hasUserDeclaredConstructor())
    Implicit(QualType(), "", "");
  if (!RD->hasUserDeclaredCopyConstructor())
    Implicit(Ctx->getLValueReferenceType(RT.withConst()),
             "const " + QName + " &", "const " + Name + " &");
  if (!RD->hasUserDeclaredCopyConstructor() &&
      !RD->hasUserDeclaredMoveConstructor() &&
      !RD->hasUserDeclaredCopyAssignment() &&
      !RD->hasUserDeclaredMoveAssignment() &&
      !RD->hasUserDeclaredDestructor())
    Implicit(Ctx->getRValueReferenceType(RT), QName + " &&", Name + " &&");
}

static OverloadedOperatorKind operatorKind(StringRef Sym) {
#define OVERLOADED_OPERATOR(Name, Spelling, Token, Unary, Binary, MemberOnly)  \
  if (Sym == Spelling)                                                         \
    return OO_##Name;
#include "clang/Basic/OperatorKinds.def"
  if (Sym == "new[]")
    return OO_Array_New;
  if (Sym == "delete[]")
    return OO_Array_Delete;
  return OO_None;
}

std::string MSXmlDocConsumer::resolveCref(StringRef Raw,
                                          const NamedDecl *Target,
                                          SourceLocation CLoc,
                                          Namer &Names,
                                          bool &AmbiguityReported) {
  DiagnosticsEngine &Diags = CI.getDiagnostics();
  StringRef S = Raw.trim();
  // f(int) names the f with those parameters; operator() is a name.
  std::optional<std::string> ParamText;
  if (S.ends_with(")")) {
    size_t From = S.find("operator");
    if (From != StringRef::npos) {
      StringRef After = S.drop_front(From + 8).ltrim();
      if (After.starts_with("()"))
        From = S.size() - After.size() + 2;
      else
        From = 0;
    } else {
      From = 0;
    }
    size_t L = S.find('(', From);
    if (L != StringRef::npos) {
      ParamText = noBlanks(S.slice(L + 1, S.size() - 1));
      S = S.take_front(L).rtrim();
    }
  }
  bool Global = S.consume_front("::");
  SmallVector<StringRef, 4> Parts;
  bool OK = !S.empty();
  if (OK)
    S.split(Parts, "::");
  // The last name: an identifier, ~C or operator<symbol>.
  enum { Ident, Dtor, Op } Kind = Ident;
  OverloadedOperatorKind OOK = OO_None;
  StringRef Last = OK ? Parts.back().trim() : StringRef();
  if (OK) {
    for (size_t K = 0; K + 1 < Parts.size(); ++K)
      if (!isValidAsciiIdentifier(Parts[K]))
        OK = false;
    if (Last.starts_with("~")) {
      Kind = Dtor;
      Last = Last.drop_front().trim();
      OK &= isValidAsciiIdentifier(Last);
    } else if (Last.starts_with("operator") &&
               (Last.size() == 8 || !isAsciiIdentifierContinue(Last[8]))) {
      Kind = Op;
      OOK = operatorKind(noBlanks(Last.drop_front(8)));
      OK &= OOK != OO_None;
    } else {
      OK &= isValidAsciiIdentifier(Last);
    }
  }

  SmallVector<CrefCand, 4> Cands;
  auto LookupLast = [&](const DeclContext *DC) {
    const auto *RD = dyn_cast<CXXRecordDecl>(DC);
    if (RD)
      RD = RD->getDefinition();
    if (Kind == Dtor) {
      if (RD && RD->getName() == Last) {
        CrefCand C;
        C.IsFunction = true;
        C.Id = "M:" + Names.qualified(RD, "Dispose");
        C.Sig = RD->getQualifiedNameAsString() + "::~" + Last.str() + "(void)";
        Cands.push_back(std::move(C));
      }
      return;
    }
    // C::C names the constructors (C alone the class).
    if (Kind == Ident && Parts.size() > 1 && RD && RD->getName() == Last) {
      constructors(RD, CLoc, Names, Cands);
      return;
    }
    SmallVector<const NamedDecl *, 4> Found;
    if (Kind == Op) {
      for (const NamedDecl *ND :
           DC->lookup(Ctx->DeclarationNames.getCXXOperatorName(OOK)))
        if (isa<FunctionDecl>(ND) && visibleBefore(ND, CLoc) &&
            !llvm::is_contained(Found, ND))
          Found.push_back(ND);
    } else {
      Found = lookupIn(DC, Last, CLoc);
    }
    llvm::stable_sort(Found, [&](const NamedDecl *A, const NamedDecl *B) {
      return before(SM().getExpansionLoc(A->getCanonicalDecl()->getLocation()),
                    SM().getExpansionLoc(B->getCanonicalDecl()->getLocation()));
    });
    for (const NamedDecl *ND : Found)
      Cands.push_back(candidate(ND, Names));
  };

  if (OK) {
    const DeclContext *DC = Global ? Ctx->getTranslationUnitDecl()
                                   : Target->getDeclContext();
    if (Parts.size() == 1) {
      // The innermost scope that has it.
      for (; DC; DC = DC->getParent()) {
        const DeclContext *RDC = DC->getRedeclContext();
        LookupLast(RDC);
        if (!Cands.empty() || Global)
          break;
        DC = RDC;
      }
    } else {
      SmallVector<const NamedDecl *, 4> Found;
      for (; DC; DC = DC->getParent()) {
        const DeclContext *RDC = DC->getRedeclContext();
        Found = lookupIn(RDC, Parts[0], CLoc);
        if (!Found.empty() || Global)
          break;
        DC = RDC;
      }
      const DeclContext *Inner = nullptr;
      for (size_t K = 0; K + 1 < Parts.size() && !Found.empty(); ++K) {
        Inner = nullptr;
        if (const auto *NS = dyn_cast<NamespaceDecl>(Found.front()))
          Inner = NS;
        else if (const auto *TD = dyn_cast<TagDecl>(Found.front()))
          Inner = TD->getDefinition();
        Found.clear();
        if (!Inner)
          break;
        if (K + 2 < Parts.size()) {
          Found = lookupIn(Inner, Parts[K + 1], CLoc);
          if (Found.empty())
            Inner = nullptr;
        }
      }
      if (Inner)
        LookupLast(Inner);
    }
  }

  // A parameter list picks the overload with those parameter types.
  if (ParamText && !Cands.empty()) {
    SmallVector<StringRef, 4> Want;
    StringRef PT = *ParamText;
    if (!PT.empty() && PT != "void")
      PT.split(Want, ',');
    SmallVector<CrefCand, 4> Match;
    for (CrefCand &C : Cands) {
      if (!C.IsFunction || C.Params.size() != Want.size())
        continue;
      bool Same = true;
      for (size_t K = 0; K != Want.size() && Same; ++K)
        Same = llvm::is_contained(C.Params[K], Want[K].str());
      if (Same)
        Match.push_back(std::move(C));
    }
    Cands = std::move(Match);
  } else if (Cands.size() > 1 && !AmbiguityReported) {
    // An overload set: C4641 (once a comment), the candidates last first,
    // and the first one declared.
    AmbiguityReported = true;
    Diags.Report(CLoc, diag::warn_ms_xml_doc_ambiguous_ref);
    for (size_t K = Cands.size(); K-- != 0;)
      Diags.Report(CLoc, K + 1 == Cands.size()
                             ? diag::note_ms_xml_doc_could_be
                             : diag::note_ms_xml_doc_or)
          << Cands[K].Sig;
  }
  std::string Id = Cands.empty() ? std::string() : Cands.front().Id;
  if (Id.empty()) {
    Diags.Report(CLoc, diag::warn_ms_xml_doc_unknown_ref)
        << Target->getNameAsString() << Raw;
    return "!:" + Raw.str();
  }
  return Id;
}

void MSXmlDocConsumer::emitEntry(Event &E,
                                 const std::vector<DocPiece> &Pieces,
                                 Namer &Names, std::string &Out) {
  DiagnosticsEngine &Diags = CI.getDiagnostics();
  SourceLocation CLoc = Pieces[E.Pieces.front()].Loc;
  if (E.A == Act::Warn) {
    Diags.Report(CLoc, diag::warn_ms_xml_doc_invalid_target);
    return;
  }
  if (E.A != Act::Emit || !E.Named)
    return;
  const NamedDecl *ND = E.Named;
  std::string Id = Names.id(ND);
  if (Id.empty())
    return;

  std::string Text;
  for (unsigned I = 0; I != E.Pieces.size(); ++I) {
    if (I)
      Text += '\n';
    Text += Pieces[E.Pieces[I]].Text;
  }
  XmlReader R(Text);
  if (!R.run()) {
    Diags.Report(CLoc, diag::warn_ms_xml_doc_badly_formed)
        << ND->getNameAsString() << R.Error;
    Out += "<!-- Discarding badly formed XML document comment for member '" +
           escapeAttr(Id) + "'. -->\r\n";
    return;
  }
  std::string Body;
  bool AmbiguityReported = false;
  for (const XmlReader::Frag &F : R.Out)
    Body += F.IsCref ? escapeAttr(resolveCref(F.Text, ND, CLoc, Names,
                                              AmbiguityReported))
                     : F.Text;

  bool DeclOnly = false;
  if (const auto *FD = dyn_cast<FunctionDecl>(ND))
    DeclOnly = !FD->doesThisDeclarationHaveABody() && !FD->isPureVirtual() &&
               !FD->isDeleted() && !FD->isDefaulted() && !E.Multi;
  else if (const auto *TD = dyn_cast<TagDecl>(ND))
    DeclOnly = E.DeclTrue || !TD->isThisDeclarationADefinition();

  FileID FID = SM().getFileID(CLoc);
  SmallString<256> Path;
  if (OptionalFileEntryRef FE = SM().getFileEntryRefForID(FID))
    Path = FE->getName();
  llvm::sys::fs::make_absolute(Path);
  llvm::sys::path::remove_dots(Path, /*remove_dot_dot=*/true);
  llvm::sys::path::native(Path);

  Out += "<member name=\"" + escapeAttr(Id) + "\" decl=\"" +
         (DeclOnly ? "true" : "false") + "\" source=\"" +
         escapeAttr(Path) + "\" line=\"" +
         llvm::utostr(SM().getExpansionLineNumber(CLoc)) + "\">\r\n";
  Out += Body;
  Out += "\r\n</member>\r\n";
}

/// The text Windows gives for a failed open (cl prints it in C4632).
static std::string openFailure(std::error_code EC) {
  if (EC == std::errc::no_such_file_or_directory)
    return "The system cannot find the path specified.";
  if (EC == std::errc::invalid_argument)
    return "The filename, directory name, or volume label syntax is "
           "incorrect.";
  if (EC == std::errc::permission_denied ||
      EC == std::errc::is_a_directory)
    return "Access is denied.";
  return EC.message();
}

void MSXmlDocConsumer::HandleTranslationUnit(ASTContext &C) {
  // The writer's own output file and absolute source paths (as
  // HeaderIncludeGen does for its file).
  auto BypassSandbox = llvm::sys::sandbox::scopedDisable();
  Ctx = &C;
  DiagnosticsEngine &Diags = CI.getDiagnostics();
  if (Diags.hasErrorOccurred())
    return;

  visitContext(C.getTranslationUnitDecl(), Mode::Normal);

  // The doc comments of every file entered.
  std::vector<DocPiece> Pieces;
  llvm::DenseSet<FileID> Scanned;
  auto Scan = [&](FileID FID) {
    if (FID.isInvalid() || !Scanned.insert(FID).second ||
        !SM().getFileEntryRefForID(FID))
      return;
    bool Invalid = false;
    StringRef Buf = SM().getBufferData(FID, &Invalid);
    if (!Invalid)
      scanFile(Buf, SM().getLocForStartOfFile(FID), Pieces);
  };
  Scan(SM().getMainFileID());
  for (FileID FID : *Files)
    Scan(FID);
  for (const Event &E : Events)
    Scan(SM().getFileID(E.Loc));
  llvm::erase_if(Pieces, [&](const DocPiece &P) {
    for (const SourceRange &R : *Skipped)
      if (SM().getFileID(R.getBegin()) == SM().getFileID(P.Loc) &&
          !before(P.Loc, R.getBegin()) && before(P.Loc, R.getEnd()))
        return true;
    return false;
  });
  llvm::stable_sort(Pieces, [&](const DocPiece &A, const DocPiece &B) {
    return before(A.Loc, B.Loc);
  });

  // Declarations and the points of function bodies, in source order
  // (stable: a struct comes before the variable it declares).
  for (unsigned I = 0; I != Events.size(); ++I)
    if (Events[I].A != Act::Pass)
      Points.push_back({Events[I].Loc, PointKind::Event, I});
  llvm::stable_sort(Points, [&](const Point &A, const Point &B) {
    return before(A.Loc, B.Loc);
  });

  SmallVector<unsigned, 4> Swallowing;
  for (unsigned I = 0; I != Events.size(); ++I)
    if (Events[I].SwallowEnd.isValid())
      Swallowing.push_back(I);

  // Each comment goes to the next declaration; one in the body of an
  // explicit specialization to the specialization; in a function body see
  // the file comment.
  SmallVector<unsigned, 4> Pending;
  bool Discarded = false;
  auto Discard = [&](SourceLocation L) {
    Events.push_back({nullptr, nullptr, L, Act::Warn, false, {}, false,
                      SourceLocation()});
    Events.back().Pieces.append(Pending.begin(), Pending.end());
    Pending.clear();
  };
  size_t PI = 0;
  for (size_t K = 0; K <= Points.size(); ++K) {
    for (; PI != Pieces.size() &&
           (K == Points.size() || before(Pieces[PI].Loc, Points[K].Loc));
         ++PI) {
      const DocPiece &P = Pieces[PI];
      auto Owner = llvm::find_if(Swallowing, [&](unsigned I) {
        return before(Events[I].Loc, P.Loc) &&
               before(P.Loc, Events[I].SwallowEnd);
      });
      if (Owner != Swallowing.end())
        Events[*Owner].Pieces.push_back(static_cast<unsigned>(PI));
      else if (!Discarded)
        Pending.push_back(static_cast<unsigned>(PI));
    }
    if (K == Points.size())
      break;
    const Point &Pt = Points[K];
    switch (Pt.K) {
    case PointKind::Event:
      Events[Pt.Index].Pieces.append(Pending.begin(), Pending.end());
      Pending.clear();
      Discarded = false;
      break;
    case PointKind::Stmt:
    case PointKind::BlockEnd:
      if (!Pending.empty()) {
        Discard(Pending.empty() ? Pt.Loc : Pieces[Pending.front()].Loc);
        Discarded = true;
      }
      break;
    case PointKind::TplDecl:
      if (!Pending.empty())
        Discard(Pieces[Pending.front()].Loc);
      Discarded = false;
      break;
    case PointKind::TplStmt:
      Pending.clear();
      break;
    case PointKind::BodyEnd:
      if (Bodies[Pt.Index].Template)
        Pending.clear();
      else if (!Pending.empty())
        Discard(Pieces[Pending.front()].Loc);
      Discarded = false;
      break;
    }
  }

  // Entries in source order; an enum after its enumerators.
  std::vector<std::pair<SourceLocation, unsigned>> Out;
  for (unsigned I = 0; I != Events.size(); ++I) {
    const Event &E = Events[I];
    if (E.Pieces.empty())
      continue;
    SourceLocation Key = E.Loc;
    // (Not for an enum in a class.)
    if (const auto *ED = dyn_cast_or_null<EnumDecl>(E.Named))
      if (!ED->getDeclContext()->getRedeclContext()->isRecord() &&
          ED->isThisDeclarationADefinition() &&
          ED->getBraceRange().getEnd().isValid())
        Key = SM().getExpansionLoc(ED->getBraceRange().getEnd());
    Out.push_back({Key, I});
  }
  llvm::stable_sort(Out, [&](const auto &A, const auto &B) {
    return before(A.first, B.first);
  });

  Namer Names(C);
  std::string Doc = "<?xml version=\"1.0\"?><doc>\r\n<members>\r\n";
  for (const auto &KI : Out)
    emitEntry(Events[KI.second], Pieces, Names, Doc);
  Doc += "</members>\r\n</doc>";

  // A file that cannot be written: C4632 at the end of the source, no file.
  // A ':' past a drive designator is no file name for cl (/doc: gives the
  // name ":.xdc": C4632, ERROR_INVALID_NAME); opened as is it would write an
  // NTFS stream of the directory.
  StringRef Name = OutFile;
  if (Name.size() >= 2 && llvm::isAlpha(Name[0]) && Name[1] == ':')
    Name = Name.drop_front(2);
  if (Name.contains(':')) {
    Diags.Report(SM().getLocForEndOfFile(SM().getMainFileID()),
                 diag::warn_ms_xml_doc_cannot_open)
        << OutFile
        << openFailure(std::make_error_code(std::errc::invalid_argument));
    return;
  }
  std::error_code EC;
  llvm::raw_fd_ostream OS(OutFile, EC, llvm::sys::fs::OF_None);
  if (EC) {
    Diags.Report(SM().getLocForEndOfFile(SM().getMainFileID()),
                 diag::warn_ms_xml_doc_cannot_open)
        << OutFile << openFailure(EC);
    return;
  }
  OS << Doc;
}

} // namespace

std::unique_ptr<ASTConsumer>
clang::CreateMSXmlDocConsumer(CompilerInstance &CI, StringRef OutFile) {
  auto Skipped = std::make_shared<std::vector<SourceRange>>();
  auto Files = std::make_shared<std::vector<FileID>>();
  if (CI.hasPreprocessor())
    CI.getPreprocessor().addPPCallbacks(
        std::make_unique<SkippedRanges>(Skipped, Files));
  return std::make_unique<MSXmlDocConsumer>(CI, OutFile, std::move(Skipped),
                                            std::move(Files));
}
