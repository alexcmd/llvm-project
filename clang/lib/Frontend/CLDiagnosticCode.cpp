//===--- CLDiagnosticCode.cpp - cl.exe numbers of diagnostics -------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// CLDiagCodes.def names one cl number for a clang diagnostic. Where cl 14.51
// splits what clang reports as one diagnostic, the number is chosen here from
// the arguments of the diagnostic or the tokens at its location. Each choice
// was measured with a small source on cl 14.51 (task f251).
//
// Only errors are split here. The number of a warning must follow from its ID,
// since /wd, /we, /wo, /w<l> and #pragma warning act on IDs; the exceptions
// (C2129, C4083, C4114) are numbers that share an ID with a close relative.
//
//===----------------------------------------------------------------------===//

#include "clang/Frontend/CLDiagnosticCode.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/Type.h"
#include "clang/Basic/AllDiagnostics.h"
#include "clang/Basic/CLWarnings.h"
#include "clang/Basic/CharInfo.h"
#include "clang/Basic/Diagnostic.h"
#include "clang/Basic/IdentifierTable.h"
#include "clang/Basic/LangOptions.h"
#include "clang/Basic/SourceManager.h"
#include "clang/Basic/TokenKinds.h"
#include "clang/Lex/Lexer.h"
#include "llvm/ADT/StringSwitch.h"

using namespace clang;

namespace {

/// The arguments of a diagnostic, checked for their kind.
class DiagArgs {
  const Diagnostic &Info;

public:
  explicit DiagArgs(const Diagnostic &Info) : Info(Info) {}

  /// The integer (or %select index) \p I, -1 if it is not one.
  int64_t num(unsigned I) const {
    if (I >= Info.getNumArgs())
      return -1;
    switch (Info.getArgKind(I)) {
    case DiagnosticsEngine::ak_sint:
      return Info.getArgSInt(I);
    case DiagnosticsEngine::ak_uint:
      return static_cast<int64_t>(Info.getArgUInt(I));
    default:
      return -1;
    }
  }

  QualType type(unsigned I) const {
    if (I >= Info.getNumArgs() ||
        Info.getArgKind(I) != DiagnosticsEngine::ak_qualtype)
      return QualType();
    return QualType::getFromOpaquePtr(
        reinterpret_cast<void *>(static_cast<uintptr_t>(Info.getRawArg(I))));
  }

  bool isVoid(unsigned I) const {
    QualType T = type(I);
    return !T.isNull() && T->isVoidType();
  }

  const NamedDecl *decl(unsigned I) const {
    if (I >= Info.getNumArgs() ||
        Info.getArgKind(I) != DiagnosticsEngine::ak_nameddecl)
      return nullptr;
    return reinterpret_cast<const NamedDecl *>(
        static_cast<uintptr_t>(Info.getRawArg(I)));
  }

  DeclarationName name(unsigned I) const {
    if (I >= Info.getNumArgs())
      return DeclarationName();
    switch (Info.getArgKind(I)) {
    case DiagnosticsEngine::ak_declarationname:
      return DeclarationName::getFromOpaqueInteger(
          static_cast<uintptr_t>(Info.getRawArg(I)));
    case DiagnosticsEngine::ak_identifierinfo:
      return DeclarationName(Info.getArgIdentifier(I));
    case DiagnosticsEngine::ak_nameddecl:
      return decl(I)->getDeclName();
    default:
      return DeclarationName();
    }
  }

  const DeclContext *context(unsigned I) const {
    if (I >= Info.getNumArgs() ||
        Info.getArgKind(I) != DiagnosticsEngine::ak_declcontext)
      return nullptr;
    return reinterpret_cast<const DeclContext *>(
        static_cast<uintptr_t>(Info.getRawArg(I)));
  }

  /// The token kind a "expected %0" names, tok::unknown if it is a text.
  tok::TokenKind token(unsigned I) const {
    if (I >= Info.getNumArgs() ||
        Info.getArgKind(I) != DiagnosticsEngine::ak_tokenkind)
      return tok::unknown;
    return static_cast<tok::TokenKind>(Info.getRawArg(I));
  }

  StringRef text(unsigned I) const {
    if (I >= Info.getNumArgs())
      return StringRef();
    if (Info.getArgKind(I) == DiagnosticsEngine::ak_std_string)
      return Info.getArgStdStr(I);
    if (Info.getArgKind(I) == DiagnosticsEngine::ak_c_string)
      return Info.getArgCStr(I);
    return StringRef();
  }
};

/// The source text at the location of a diagnostic, lexed raw. A diagnostic
/// about a missing token is located at the end of the token before, so the
/// first token here is the one cl names in "missing ';' before ...".
class TokensAt {
  Token Toks[3];
  StringRef Line, Before;

  const LangOptions *LangOpts;

  static bool isTypeName(StringRef S) {
    return llvm::StringSwitch<bool>(S)
        .Cases({"void", "bool", "char", "short", "int", "long"}, true)
        .Cases({"float", "double", "signed", "unsigned", "wchar_t"}, true)
        .Cases({"char8_t", "char16_t", "char32_t"}, true)
        .Cases({"__int8", "__int16", "__int32", "__int64"}, true)
        .Default(false);
  }

public:
  TokensAt(const Diagnostic &Info, const LangOptions *LangOpts)
      : LangOpts(LangOpts) {
    for (Token &T : Toks)
      T.startToken();
    if (!LangOpts || !Info.getLocation().isValid() || !Info.hasSourceManager())
      return;
    const SourceManager &SM = Info.getSourceManager();
    auto [FID, Offset] =
        SM.getDecomposedLoc(SM.getExpansionLoc(Info.getLocation()));
    bool Invalid = false;
    StringRef Buffer = SM.getBufferData(FID, &Invalid);
    if (Invalid || Offset > Buffer.size())
      return;
    size_t Begin = Buffer.take_front(Offset).find_last_of("\r\n");
    Begin = Begin == StringRef::npos ? 0 : Begin + 1;
    Line = Buffer.substr(Begin).take_until(
        [](char C) { return C == '\n' || C == '\r'; });
    Before = Buffer.slice(Begin, Offset);
    Lexer Lex(SM.getLocForStartOfFile(FID), *LangOpts, Buffer.begin(),
              Buffer.begin() + Offset, Buffer.end());
    for (Token &T : Toks) {
      Lex.LexFromRawLexer(T);
      if (T.is(tok::eof))
        break;
    }
  }

  const Token &operator[](unsigned I) const { return Toks[I]; }

  bool isTypeKeyword(unsigned I) const {
    return Toks[I].is(tok::raw_identifier) &&
           isTypeName(Toks[I].getRawIdentifier());
  }
  bool isIdentifier(unsigned I) const {
    // A raw identifier is only lexed if there are language options.
    return Toks[I].is(tok::raw_identifier) &&
           IdentifierTable(*LangOpts)
                   .get(Toks[I].getRawIdentifier())
                   .getTokenID() == tok::identifier;
  }
  bool is(unsigned I, StringRef Spelling) const {
    return Toks[I].is(tok::raw_identifier) &&
           Toks[I].getRawIdentifier() == Spelling;
  }

  /// The last character before the location on its line, 0 if none.
  char previous() const {
    StringRef S = Before.rtrim();
    return S.empty() ? 0 : S.back();
  }

  /// "define" on a line with "#define", empty if it has no directive.
  StringRef directive() const {
    StringRef S = Line.ltrim();
    if (!S.consume_front("#"))
      return StringRef();
    return S.ltrim().take_while(
        [](char C) { return isAsciiIdentifierContinue(C); });
  }

  /// "syntax error: missing X before <token>"; before a type keyword C2144, in C C2143.
  unsigned missingBefore(bool C) const {
    if (isTypeKeyword(0))
      return C ? 2143 : 2144;
    return isIdentifier(0) ? 2146 : 2143;
  }
};

} // namespace

/// Whether an operator \p Tok that takes \p Record is declared: cl then says
/// that no overload takes the operand (C2679), else that the type does not
/// define the operator (C2676).
static bool declaresOperator(const CXXRecordDecl *Record, tok::TokenKind Tok) {
  OverloadedOperatorKind Op = OO_None;
  switch (Tok) {
#define OVERLOADED_OPERATOR(Name, Spelling, Token, Unary, Binary, MemberOnly)  \
  case tok::Token:                                                             \
    Op = OO_##Name;                                                            \
    break;
#define OVERLOADED_OPERATOR_MULTI(Name, Spelling, Unary, Binary, MemberOnly)
#include "clang/Basic/OperatorKinds.def"
  default:
    return false;
  }
  if (Op == OO_New || Op == OO_Delete || Op == OO_Coawait)
    return false;
  ASTContext &Ctx = Record->getASTContext();
  DeclarationName Name = Ctx.DeclarationNames.getCXXOperatorName(Op);
  if (Record->hasDefinition() &&
      !Record->getDefinition()->lookup(Name).empty())
    return true;
  return !Ctx.getTranslationUnitDecl()->lookup(Name).empty();
}

/// "invalid operands to binary expression (L and R)".
static unsigned invalidOperandsCode(QualType L, QualType R,
                                    tok::TokenKind Tok) {
  if (L.isNull() || R.isNull())
    return 0;
  L = L.getNonReferenceType();
  R = R.getNonReferenceType();
  if (const CXXRecordDecl *RD = L->getAsCXXRecordDecl()) {
    if (declaresOperator(RD, Tok))
      return 2679;
    return L.isConstQualified() ? 2678 : 2676;
  }
  if (L->isRecordType())
    return 0; // C: not measured
  if (R->isRecordType())
    return 2677;
  if (L->isVoidType() || R->isVoidType())
    return 2186;
  if (L->isAnyPointerType() && (Tok == tok::plus || Tok == tok::minus))
    return R->isAnyPointerType() ? 2110 : 2111;
  if (R->isAnyPointerType() && Tok == tok::minus)
    return 2113;
  bool NeedsInteger = !(Tok == tok::star || Tok == tok::slash);
  bool BadLHS = NeedsInteger ? !L->isIntegralOrUnscopedEnumerationType()
                             : !L->isArithmeticType();
  return BadLHS ? 2296 : 2297;
}

/// The number for \p Info where it depends on more than the ID; \p Code is
/// that of the table.
static unsigned refineCode(const Diagnostic &Info, const LangOptions *LangOpts,
                           unsigned Code) {
  DiagArgs Args(Info);
  const bool C = LangOpts && !LangOpts->CPlusPlus;
  auto At = [&] { return TokensAt(Info, LangOpts); };

  switch (Info.getID()) {
  // Names.
  case diag::err_undeclared_var_use:
  case diag::err_undeclared_var_use_suggest:
    return At()[1].is(tok::l_paren) ? 3861 : Code;
  case diag::err_unknown_typename:
  case diag::err_unknown_typename_suggest:
    // "using T = foo;", wherever it is.
    return At().previous() == '=' ? 2065 : Code;
  case diag::err_member_decl_does_not_match: {
    const DeclContext *DC = Args.context(1);
    DeclarationName Name = Args.name(0);
    if (DC && Name && DC->getPrimaryContext()->lookup(Name).empty())
      return 2039;
    return Code;
  }
  case diag::err_redefinition: {
    // Set by the reporting code: two initialized variables. The initializer of
    // the second is not parsed yet.
    if (Info.getCLCode() != 2374)
      return Code;
    TokensAt T = At();
    return T[1].isOneOf(tok::equal, tok::l_brace, tok::l_paren) ? 2374 : 2086;
  }
  case diag::err_conflicting_types:
    return C ? 2371 : Code;

  // Member access.
  case diag::err_typecheck_member_reference_suggestion:
    return Args.num(1) == 0 ? 2228 : Code;

  // Types.
  case diag::err_typecheck_decl_incomplete_type:
    return Args.isVoid(0) ? 2182 : Code;
  case diag::err_field_incomplete_or_sizeless:
    return Args.isVoid(1) ? 2182 : Code;
  case diag::err_sizeof_alignof_incomplete_or_sizeless_type:
    return Args.isVoid(2) ? 2070 : Code;
  case diag::err_func_returning_array_function:
    return Args.num(0) == 1 ? 2091 : Code;

  // Initialization and conversion.
  case diag::err_excess_initializers:
    // The scalar of "excess elements in scalar initializer".
    return Args.num(0) == 3 && !C ? 2440 : Code;
  case diag::err_init_conversion_failed:
    return Args.num(0) == 1 ? 2664 : Code; // a parameter
  case diag::err_typecheck_convert_int_pointer:
  case diag::err_typecheck_convert_pointer_int:
  case diag::err_typecheck_convert_incompatible:
  case diag::err_typecheck_convert_incompatible_pointer:
  case diag::err_typecheck_convert_discards_qualifiers:
    return Args.num(2) == 1 && !C ? 2664 : Code; // passing
  case diag::err_uninitialized_member_in_ctor:
    return Args.num(2) == 0 ? 2530 : Code; // reference member

  // Return statements and calls.
  case diag::ext_return_has_expr:
    return C ? 4098 : Code;
  case diag::ext_return_missing_expr:
    return C ? 4033 : Code;
  case diag::err_typecheck_call_too_few_args:
  case diag::err_typecheck_call_too_few_args_one:
  case diag::err_typecheck_call_too_few_args_at_least:
  case diag::err_typecheck_call_too_few_args_at_least_one:
    return C || Args.num(0) == 0 ? 2198 : Code;
  case diag::err_typecheck_call_too_many_args:
  case diag::err_typecheck_call_too_many_args_one:
  case diag::err_typecheck_call_too_many_args_at_most:
  case diag::err_typecheck_call_too_many_args_at_most_one:
    return C || Args.num(0) == 0 ? 2197 : Code;

  // Operators.
  case diag::err_typecheck_invalid_operands:
    return invalidOperandsCode(Args.type(0), Args.type(1), At()[0].getKind());
  case diag::err_typecheck_unary_expr: {
    QualType T = Args.type(0);
    if (T.isNull() || !T->isRecordType())
      return Code;
    return At()[0].is(tok::exclaim) ? 2678 : 2675;
  }
  case diag::err_typecheck_illegal_increment_decrement:
    // Postfix: no operand follows.
    return At()[1].isOneOf(tok::raw_identifier, tok::l_paren)
               ? Code
               : 2676;
  case diag::err_typecheck_expression_not_modifiable_lvalue:
    return At()[0].isOneOf(tok::plusplus, tok::minusminus) ? 2105 : Code;
  case diag::err_typecheck_assign_const:
    if (C)
      return 2166;
    return At()[0].isOneOf(tok::plusplus, tok::minusminus) ? 2105 : Code;

  // Constant expressions.
  case diag::err_static_assert_failed:
    return Args.num(0) == 0 ? 2338 : Code; // with a message
  case diag::err_static_assert_requirement_failed:
    return Args.num(1) == 0 ? 2338 : Code;
  case diag::err_expr_not_cce:
    if (Args.num(0) == 0)
      return 2051; // case value
    return Args.num(0) == 2 ? 2975 : Code; // template argument

  // Templates.
  case diag::err_template_arg_list_different_arity:
    return Args.num(0) == 1 ? 2977 : Code; // too many

  // Syntax.
  case diag::err_expected_class_name:
    return At().isIdentifier(0) ? Code : 2059;
  case diag::err_expected_expression:
  case diag::err_expected_statement: {
    TokensAt T = At();
    if (T.is(0, "else"))
      return 2181;
    return T.is(0, "catch") ? 2318 : Code;
  }
  case diag::err_expected_semi_declaration:
  case diag::err_expected_semi_after_expr:
  case diag::err_expected_semi_after_stmt:
  case diag::err_expected_semi_after_static_assert:
  case diag::err_expected_fn_body:
    return At().missingBefore(C);
  case diag::err_invalid_token_after_toplevel_declarator: {
    TokensAt T = At();
    return T[0].is(tok::char_constant) ? 2059 : T.missingBefore(C);
  }
  case diag::err_expected_semi_decl_list: {
    TokensAt T = At();
    // "int a b;" in a class: cl reads b as an override specifier.
    return T.isIdentifier(0) ? 3646 : T.missingBefore(C);
  }
  case diag::err_expected_after: {
    TokensAt T = At();
    StringRef After = Args.text(0);
    if ((After == "class" || After == "struct" || After == "union" ||
         After == "enum") &&
        T[0].isNot(tok::eof))
      return 2628;
    return T.missingBefore(C);
  }
  case diag::err_expected_lparen_after: {
    TokensAt T = At();
    if (T.isTypeKeyword(0))
      return 2062;
    return T.isIdentifier(0) ? 2061 : 2059;
  }
  case diag::err_expected: {
    TokensAt T = At();
    switch (Args.token(0)) {
    case tok::identifier:
    case tok::r_square:
      return 2059;
    case tok::r_brace:
      return T[0].is(tok::eof) ? 1075 : 2059;
    case tok::l_paren:
      return T.isTypeKeyword(0) ? 2062 : 2059;
    case tok::colon:
      return T.isTypeKeyword(0) ? 2062 : T.missingBefore(C);
    default:
      return T.missingBefore(C);
    }
  }

  // Preprocessor.
  case diag::err_pp_missing_macro_name:
  case diag::err_pp_macro_not_identifier: {
    StringRef D = At().directive();
    if (D == "define")
      return 2007;
    return D == "undef" ? 4006 : Code;
  }

  // Warnings.
  case diag::warn_undefined_internal: {
    // A function declared static; in an unnamed namespace it is C5046.
    const auto *FD = dyn_cast_or_null<FunctionDecl>(Args.decl(1));
    return FD && FD->getStorageClass() == SC_Static && !FD->isCXXClassMember()
               ? 2129
               : Code;
  }
  case diag::warn_pragma_warning_expected:
    return At()[0].is(tok::raw_identifier) ? 4083 : Code;
  case diag::warn_duplicate_declspec:
  case diag::ext_duplicate_declspec:
  case diag::ext_warn_duplicate_declspec: {
    StringRef S = Args.text(0);
    return S == "const" || S == "volatile" ? 4114 : Code;
  }
  default:
    return Code;
  }
}

unsigned clang::clDiagnosticCode(const Diagnostic &Info,
                                 const LangOptions *LangOpts,
                                 const char *&Text) {
  Text = nullptr;
  if (Info.getID() >= diag::DIAG_UPPER_LIMIT)
    return 0;
  const char *TableText = nullptr;
  const unsigned TableCode = clDiagCode(Info.getID(), TableText);
  unsigned Code = Info.getCLCode() ? Info.getCLCode() : TableCode;
  // A diagnostic that comes from a stored one has a text but no arguments.
  if (Info.getNumArgs() == 0 && TableText && StringRef(TableText).contains('%'))
    return Code;
  Code = refineCode(Info, LangOpts, Code);
  if (Code == TableCode)
    Text = TableText;
  else if (Info.getID() == diag::err_undeclared_var_use)
    Text = "%0: identifier not found";
  else if (Info.getID() == diag::err_undeclared_var_use_suggest)
    Text = "%0: identifier not found; did you mean %1?";
  return Code;
}
