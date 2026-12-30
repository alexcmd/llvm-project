//===--- CLWarnings.h - Maps some cl.exe warning ids  -----------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
//  This file implements the Diagnostic-related interfaces.
//
//===----------------------------------------------------------------------===//

#include "clang/Basic/CLWarnings.h"
#include "clang/Basic/AllDiagnostics.h"
#include "clang/Basic/DiagnosticCategories.h"
#include "clang/Basic/DiagnosticIDs.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/STLExtras.h"
#include <optional>
#include <vector>

using namespace clang;

std::optional<diag::Group>
clang::diagGroupFromCLWarningID(unsigned CLWarningID) {
  switch (CLWarningID) {
  // Each id was checked on both sides: cl.exe /W4 prints the Cxxxx for a small
  // trigger and clang-cl /Wall prints the group tag for the same trigger.
  // Ids with no matching clang tag stay unmapped (silent under /wd, cl style).
  case 4005: return diag::Group::MacroRedefined;
  case 4013: return diag::Group::ImplicitFunctionDeclare;
  case 4047: return diag::Group::IncompatiblePointerTypes;
  case 4068: return diag::Group::UnknownPragmas;
  case 4090: return diag::Group::IncompatiblePointerTypesDiscardsQualifiers;
  case 4100: return diag::Group::UnusedParameter;
  case 4101: return diag::Group::UnusedVariable;
  case 4133: return diag::Group::IncompatiblePointerTypes;
  case 4141: return diag::Group::DuplicateDeclSpecifier;
  // UE-C4244-SHORTEN: 64-to-32 narrowing; from size_t it is C4267.
  case 4244: return diag::Group::ShortenInt64To32;
  case 4267: return diag::Group::ShortenSizeT;
  case 4245: return diag::Group::SignConversion;
  case 4311: return diag::Group::PointerToIntCast;
  case 4456: return diag::Group::Shadow;
  // CL-SHADOW: parameter hidden by a local; class member hidden.
  case 4457: return diag::Group::Shadow;
  case 4458: return diag::Group::Shadow;
  case 4459: return diag::Group::Shadow;
  case 4552: return diag::Group::UnusedValue;
  case 4700: return diag::Group::Uninitialized;
  case 4702: return diag::Group::UnreachableCodeReturn;
  case 4706: return diag::Group::Parentheses;
  case 4715: return diag::Group::ReturnType;
  case 4717: return diag::Group::InfiniteRecursion;
  case 4724: return diag::Group::DivZero;
  case 4910: return diag::Group::DllexportExplicitInstantiationDecl;
  case 4996: return diag::Group::DeprecatedDeclarations;
  }
  // CL-WARNING-DEFAULTS: ids found by the /W4 survey (tasks/compat/13): cl.exe
  // and clang-cl report the same line of the same probe. Groups without a
  // named def are looked up by name.
  const char *Name = nullptr;
  switch (CLWarningID) {
  case 4010: Name = "comment"; break;
  case 4189: Name = "microsoft-unused-initialized-variable"; break;
  // B13: /Zc:forScope- loop variable against another declaration.
  case 4288: Name = "microsoft-old-for-scope"; break;
  // CL-SIGN-COMPARE.
  case 4018: Name = "microsoft-sign-compare-relational"; break;
  case 4389: Name = "microsoft-sign-compare-equality"; break;
  case 4057: Name = "pointer-sign"; break;
  // CL-DX-PP-UNDEF-CALL: #if name(...) with name not a macro.
  case 4067: Name = "microsoft-pp-undefined-call"; break;
  // UE-DECLSPEC-LEFT: __declspec(x) class C ... (no declarator).
  case 4091: Name = "declspec-attribute-ignored"; break;
  case 4062: Name = "switch"; break;
  // CL-ENUM-CASE-RANGE: case value that names no enumerator (cl mode only).
  case 4060: Name = "microsoft-switch-no-labels"; break;
  case 4065: Name = "microsoft-switch-only-default"; break;
  case 4063: Name = "microsoft-switch-case-not-in-enum"; break;
  case 4099: Name = "mismatched-tags"; break;
  case 4102: Name = "unused-label"; break;
  // UE-PRAGMA-PACK-C4103: #pragma pack changed across an #include.
  case 4103: Name = "pragma-pack"; break;
  // CL-PREDEF-SET: #define or #undef of __FUNCTION__ and the like.
  case 4117: Name = "microsoft-reserved-macro-name"; break;
  case 4131: Name = "deprecated-non-prototype"; break;
  case 4150: Name = "delete-incomplete"; break;
  case 4191: Name = "cast-function-type-mismatch"; break;
  case 4201: Name = "microsoft-anon-tag"; break;
  // CL-DX-PERMISSIVE / CL-DX-CAST-RVALUE-REF: class rvalue used as lvalue,
  // both for &T() and for (T&)T().
  case 4238: Name = "address-of-temporary"; break;
  // CL-DX-REF-BINDING: non-const lvalue reference bound to a class rvalue.
  case 4239: Name = "microsoft-reference-binding"; break;
  case 4263: Name = "overloaded-virtual"; break;
  case 4264: Name = "overloaded-virtual"; break;
  case 4305: Name = "constant-conversion"; break;
  // CL-DX-VOID-MAIN: main returning a type other than int (/permissive-).
  case 4326: Name = "main-return-type"; break;
  case 4307: Name = "integer-overflow"; break;
  case 4309: Name = "constant-conversion"; break;
  case 4390: Name = "empty-body"; break;
  case 4431: Name = "implicit-int"; break;
  case 4463: Name = "bitfield-constant-conversion"; break;
  case 4471: Name = "microsoft-enum-forward-reference"; break;
  case 4505: Name = "unused-function"; break;
  // UE-NOISE: expression before comma has no effect (off by default in cl).
  case 4548: Name = "unused-comma-left-operand"; break;
  case 4554: Name = "shift-op-parentheses"; break;
  // CL-IDENTITY(MM-PREFETCH-HINT): out-of-range intrinsic immediate.
  case 4556: Name = "microsoft-intrinsic-immediate-range"; break;
  // CL-C4056: floating constant out of the 64-bit range converted to integer.
  case 4056: Name = "microsoft-float-constant-overflow"; break;
  // CL-EH-NO-UNWIND: try without /EH.
  case 4530: Name = "microsoft-eh-no-unwind"; break;
  case 4595: Name = "inline-new-delete"; break;
  // CL-DX-EXPLICIT-INST-UNDEFINED: undefined member explicitly instantiated.
  case 4661: Name = "microsoft-explicit-instantiation-undefined-member"; break;
  case 4596: Name = "microsoft-extra-qualification"; break;
  case 4625: Name = "defaulted-function-deleted"; break;
  case 4701: Name = "sometimes-uninitialized"; break;
  case 4723: Name = "division-by-zero"; break;
  // UE-NARROWING-C4838: narrowing in a variable's aggregate initializer.
  case 4838: Name = "microsoft-init-list-narrowing"; break;
  // CL-DX-NONPOD-VARARG: non-trivial class object passed through '...'.
  case 4840: Name = "microsoft-non-pod-varargs"; break;
  // CL-EXEC-CHARSET: a character the execution character set lacks.
  case 4566: Name = "microsoft-unrepresentable-char"; break;
  // CL-ATTR-AFTER-TYPE: attribute needs a later /std.
  case 4200: Name = "microsoft-zero-sized-array-member"; break;
  case 5051: Name = "microsoft-attribute-requires-std"; break;
  // CL-ASAN-NO-DEBUG-INFO: /fsanitize=address without /Zi or /Z7.
  case 5072: Name = "microsoft-asan-no-debug-info"; break;
  // CL-HEADER-UNITS: /headerUnit values.
  case 5210: Name = "microsoft-header-unit-reference"; break;
  case 5058: Name = "microsoft-header-unit-file"; break;
  case 5030: Name = "unknown-attributes"; break;
  case 5244: Name = "include-angled-in-module-purview"; break;
  // CL attribute and layout warnings (cl 19.44, observed).
  case 4648: Name = "microsoft-carries-dependency-ignored"; break;
  case 4649: Name = "microsoft-attribute-ignored-context"; break;
  case 5222: Name = "microsoft-reserved-attribute-name"; break;
  case 4359: Name = "microsoft-alignas-underaligned"; break;
  case 4848: Name = "microsoft-no-unique-address"; break;
  // CL-PRAGMA-DEPRECATED: use of a name listed in #pragma deprecated.
  case 4995: Name = "microsoft-pragma-deprecated"; break;
  case 4918: Name = "microsoft-pragma-optimize-list"; break;
  // CL-C4804: a bool ordered with another type, a < b < c.
  case 4804: Name = "microsoft-unsafe-bool-operation"; break;
  // CL-DOC: /doc comments.
  case 4632: Name = "microsoft-xml-doc-file"; break;
  case 4634: Name = "microsoft-xml-doc-target"; break;
  case 4635: Name = "microsoft-xml-doc-badly-formed"; break;
  case 4638: Name = "microsoft-xml-doc-unknown-ref"; break;
  case 4641: Name = "microsoft-xml-doc-ambiguous-ref"; break;
  case 4324: Name = "microsoft-padded-alignas"; break;
  // CL-C4121: member alignment lowered by pack needed padding.
  case 4121: Name = "microsoft-packing-sensitive-alignment"; break;
  case 5038: Name = "reorder-ctor"; break;
  // UE-C5046: a dead inline body uses a member declared here with its
  // definition in another file (skia-simplify.cpp). cl's C5046.
  case 5046: Name = "undefined-internal"; break;
  case 5054: Name = "deprecated-enum-enum-conversion"; break;
  case 5061: Name = "deprecated-comma-subscript"; break;
  case 5205: Name = "delete-abstract-non-virtual-dtor"; break;
  case 5263: Name = "pessimizing-move"; break;
  case 5266: Name = "ignored-qualifiers"; break;
  // UE-NO-SPECIALIZATIONS: specializing a no_specializations template (cl
  // 14.51: C5278, level 1); the STL's cl branches disable it around their own
  // specializations.
  case 5278: Name = "invalid-specialization"; break;
  // CL-ANALYZE: the findings of /analyze with cl's meaning.
  case 6001: Name = "cl-analysis-6001"; break;
  case 6011: Name = "cl-analysis-6011"; break;
  case 6308: Name = "cl-analysis-6308"; break;
  case 6385: Name = "cl-analysis-6385"; break;
  case 6386: Name = "cl-analysis-6386"; break;
  }
  if (Name)
    return DiagnosticIDs::getGroupForWarningOption(Name);
  return {};
}

llvm::SmallVector<diag::Group, 4>
clang::diagGroupsFromCLWarningID(unsigned CLWarningID) {
  llvm::SmallVector<diag::Group, 4> Groups;
  if (auto G = diagGroupFromCLWarningID(CLWarningID))
    Groups.push_back(*G);
  // UE-WD5054: cl's C5054 is one id for what clang reports under three groups
  // (named and anonymous enum arithmetic, enum comparison); measured with
  // cl /std:c++20 /W4.
  const char *Extra[4] = {};
  if (CLWarningID == 5054) {
    Extra[0] = "deprecated-anon-enum-enum-conversion";
    Extra[1] = "deprecated-enum-compare";
  }
  if (CLWarningID == 4238)
    Extra[0] = "microsoft-rvalue-cast-to-reference";
  // CL-C4701-LOOP: a variable set only in a loop ("may be uninitialized").
  if (CLWarningID == 4701)
    Extra[0] = "conditional-uninitialized";
  // CL-C4702: statements after return/throw/for(;;), not only a return.
  if (CLWarningID == 4702)
    Extra[0] = "unreachable-code";
  // CL-PRECEDENCE: C4554 is also a & b == c (cl-mode diagnostic).
  if (CLWarningID == 4554)
    Extra[0] = "microsoft-precedence-bitwise-rel";
  // CL-C-WARNINGS: C4047 is also the pointer/integer conversion.
  if (CLWarningID == 4047)
    Extra[0] = "int-conversion";
  // CL-C4244: next to the 64-to-32-bit case, and the literals clang reports
  // with their value (int i = 1.5;).
  if (CLWarningID == 4244) {
    Extra[0] = "microsoft-float-int-conversion-loss";
    Extra[1] = "microsoft-narrowing-conversion-loss";
    Extra[2] = "microsoft-int-conversion-loss";
    Extra[3] = "literal-conversion";
  }
  for (const char *Name : Extra)
    if (Name)
      if (auto G = DiagnosticIDs::getGroupForWarningOption(Name))
        Groups.push_back(*G);
  return Groups;
}

// CL-PRAGMA-WARNING-EXACT: each id was checked with cl 19.44 /W1, /W3 and /W4
// with and without #pragma warning(error : n) and (default : n) on probes
// with the cl trigger and the other cases of the clang group: the clang
// diagnostics below fire on the same lines. Ids left out have a broader group
// (4267 shorten-*, 4456/4459 shadow, 4702 unreachable-code-return, 4101/4189
// unused-variable, ...), more than one level (4244) or catch fewer
// cases than cl; for those of them that have rows and a level in
// CLDiagCodes.def the rows alone are used. Off-by-default warnings carry the level default turns them on
// at; level 0 is for the code analysis warnings, which have none.
namespace {
struct CLExactWarning {
  unsigned short ID;
  unsigned char Level;
  bool AllMapped;      // every group diagGroupsFromCLWarningID gives
  const char *Group;   // or this group
  unsigned Diags[2];   // and/or these diagnostics of a broader group
};
} // namespace

static const CLExactWarning CLExact[] = {
    {4005, 1, true, nullptr, {}},
    {4013, 3, true, nullptr, {}},
    {4018, 3, true, nullptr, {}},
    {4057, 4, true, nullptr, {}},
    {4060, 3, true, nullptr, {}},
    {4062, 4, true, nullptr, {}},
    {4063, 4, true, nullptr, {}},
    {4065, 3, true, nullptr, {}},
    {4067, 1, true, nullptr, {}},
    // Discarded qualifiers one level down; nested levels are not C4090.
    {4090, 1, false, nullptr, {diag::ext_typecheck_convert_discards_qualifiers}},
    {4100, 4, true, nullptr, {}},
    {4102, 3, true, nullptr, {}},
    {4150, 2, true, nullptr, {}},
    {4200, 2, true, nullptr, {}},
    // &T() only; (T&)T() is C4239 in cl.
    {4238, 4, false, "address-of-temporary", {}},
    {4239, 4, true, nullptr, {}},
    {4288, 1, true, nullptr, {}},
    {4307, 2, true, nullptr, {}},
    {4359, 1, true, nullptr, {}},
    {4389, 4, true, nullptr, {}},
    {4431, 4, true, nullptr, {}},
    {4463, 4, true, nullptr, {}},
    {4471, 4, true, nullptr, {}},
    {4530, 1, true, nullptr, {}},
    {4548, 1, true, nullptr, {}},
    // a << b + c and a & b == c; a && b || c is not C4554.
    {4554, 3, true, nullptr, {diag::warn_precedence_bitwise_rel}},
    {4556, 1, true, nullptr, {}},
    {4566, 1, true, nullptr, {}},
    {4595, 3, true, nullptr, {}},
    {4596, 4, true, nullptr, {}},
    {4632, 1, true, nullptr, {}},
    {4634, 4, true, nullptr, {}},
    {4635, 3, true, nullptr, {}},
    {4638, 3, true, nullptr, {}},
    {4641, 3, true, nullptr, {}},
    {4648, 3, true, nullptr, {}},
    // if (a = b); the rest of -Wparentheses is not C4706.
    {4706, 4, false, nullptr, {diag::warn_condition_is_assignment}},
    {4838, 1, true, nullptr, {}},
    {4840, 4, true, nullptr, {}},
    {4848, 1, true, nullptr, {}},
    {4910, 1, true, nullptr, {}},
    {4918, 4, true, nullptr, {}},
    {4995, 3, true, nullptr, {}},
    {5038, 4, true, nullptr, {}},
    {5046, 2, true, nullptr, {}},
    {5054, 4, true, nullptr, {}},
    {5061, 4, true, nullptr, {}},
    {5205, 4, true, nullptr, {}},
    // std::move of a temporary; of a returned local it is not C5263.
    {5263, 4, false, nullptr, {diag::warn_pessimizing_move_on_initialization}},
    // Qualifiers on a return type; on a reference typedef it is not C5266.
    {5266, 4, false, nullptr, {diag::warn_qual_return_type}},
    // CL-ANALYZE: /W does not matter to them (level 0).
    {6001, 0, true, nullptr, {}},
    {6011, 0, true, nullptr, {}},
    {6308, 0, true, nullptr, {}},
    {6385, 0, true, nullptr, {}},
    {6386, 0, true, nullptr, {}},
};

bool clang::exactDiagsFromCLWarningID(unsigned ID, unsigned &Level,
                                      llvm::SmallVectorImpl<diag::Group> &Groups,
                                      llvm::SmallVectorImpl<unsigned> &Diags) {
  for (const CLExactWarning &E : CLExact) {
    if (E.ID != ID)
      continue;
    Level = E.Level;
    if (E.AllMapped)
      Groups.append(diagGroupsFromCLWarningID(ID));
    if (E.Group)
      if (auto G = DiagnosticIDs::getGroupForWarningOption(E.Group))
        Groups.push_back(*G);
    for (unsigned D : E.Diags)
      if (D)
        Diags.push_back(D);
    return true;
  }
  return false;
}

std::optional<unsigned> clang::clAnalysisWarningID(unsigned DiagID) {
  // They are next to each other; asked for every diagnostic.
  if (DiagID < diag::warn_cl_analysis || DiagID > diag::warn_cl_analysis_6386)
    return std::nullopt;
  if (DiagID == diag::warn_cl_analysis)
    return 0;
  unsigned Code = clDiagCode(DiagID);
  if (!isCLAnalysisWarningNumber(Code))
    return std::nullopt;
  return Code;
}

namespace {
struct CLDiagRow {
  unsigned DiagID;
  unsigned Code;
  const char *Text;
};
struct CLLevelRow {
  unsigned Code;
  unsigned Level;
};
} // namespace

static const CLDiagRow CLDiagRows[] = {
#define CLDIAG(ID, CODE) {diag::ID, CODE, nullptr},
#define CLDIAG_TEXT(ID, CODE, TEXT) {diag::ID, CODE, TEXT},
#include "clang/Basic/CLDiagCodes.def"
};

static const CLLevelRow CLLevelRows[] = {
#define CLWARNLEVEL(CODE, LEVEL) {CODE, LEVEL},
#include "clang/Basic/CLDiagCodes.def"
};

unsigned clang::clDiagCode(unsigned DiagID, const char *&Text) {
  // The file is sorted by number.
  static const std::vector<CLDiagRow> ByID = [] {
    std::vector<CLDiagRow> Rows(std::begin(CLDiagRows), std::end(CLDiagRows));
    llvm::sort(Rows, [](const CLDiagRow &A, const CLDiagRow &B) {
      return A.DiagID < B.DiagID;
    });
    return Rows;
  }();
  Text = nullptr;
  auto It = llvm::partition_point(
      ByID, [&](const CLDiagRow &Row) { return Row.DiagID < DiagID; });
  if (It == ByID.end() || It->DiagID != DiagID)
    return 0;
  Text = It->Text;
  return It->Code;
}

/// The lowest /W level that reports C<Code>; 0 if it was not measured or is not
/// the same in all cases (C4244).
static unsigned clWarningLevelOf(unsigned Code) {
  for (const CLLevelRow &Row : CLLevelRows)
    if (Row.Code == Code)
      return Row.Level;
  return 0;
}

/// The diagnostics with the number \p Number that can be mapped.
static void tableWarnings(const DiagnosticIDs &IDs, unsigned Number,
                          llvm::SmallVectorImpl<unsigned> &Diags) {
  for (const CLDiagRow &Row : CLDiagRows)
    if (Row.Code == Number && IDs.isWarningOrExtension(Row.DiagID))
      Diags.push_back(Row.DiagID);
}

void clang::clWarningDiags(const DiagnosticIDs &IDs, unsigned Number,
                           llvm::SmallVectorImpl<unsigned> &Diags) {
  llvm::SmallVector<diag::kind, 64> Members;
  for (diag::Group Group : diagGroupsFromCLWarningID(Number))
    IDs.getDiagnosticsInGroup(diag::Flavor::WarningOrError,
                              DiagnosticIDs::getWarningOptionForGroup(Group),
                              Members);
  for (diag::kind Diag : Members)
    if (clDiagCode(Diag) == 0)
      Diags.push_back(Diag);
  tableWarnings(IDs, Number, Diags);
}

bool clang::clExactWarningDiags(const DiagnosticIDs &IDs, unsigned Number,
                                unsigned &Level,
                                llvm::SmallVectorImpl<unsigned> &Diags) {
  llvm::SmallVector<diag::Group, 4> Groups;
  llvm::SmallVector<unsigned, 2> Single;
  if (exactDiagsFromCLWarningID(Number, Level, Groups, Single)) {
    llvm::SmallVector<diag::kind, 64> Members;
    for (diag::Group Group : Groups)
      IDs.getDiagnosticsInGroup(diag::Flavor::WarningOrError,
                                DiagnosticIDs::getWarningOptionForGroup(Group),
                                Members);
    Members.append(Single.begin(), Single.end());
    for (diag::kind Diag : Members) {
      unsigned Code = clDiagCode(Diag);
      if (Code == 0 || Code == Number)
        Diags.push_back(Diag);
    }
  } else {
    Level = clWarningLevelOf(Number);
  }
  tableWarnings(IDs, Number, Diags);
  // A number cl reports at more than one level (C4244) still has its rows for 'error: n'; 'default' has no level for it.
  return !Diags.empty();
}

llvm::SmallVector<std::string, 4>
clang::clWarningOptionNames(const DiagnosticIDs &IDs, unsigned Number) {
  llvm::SmallVector<std::string, 4> Names;
  llvm::SmallVector<diag::kind, 64> Members;
  for (diag::Group Group : diagGroupsFromCLWarningID(Number)) {
    llvm::StringRef Name = DiagnosticIDs::getWarningOptionForGroup(Group);
    IDs.getDiagnosticsInGroup(diag::Flavor::WarningOrError, Name, Members);
    Names.push_back(Name.str());
  }
  bool Exact = llvm::all_of(Members, [&](diag::kind Diag) {
    unsigned Code = clDiagCode(Diag);
    return Code == 0 || Code == Number;
  });
  if (!Exact)
    Names.clear();
  llvm::SmallVector<unsigned, 8> Rows;
  tableWarnings(IDs, Number, Rows);
  if (!Exact || llvm::any_of(Rows, [&](unsigned Diag) {
        return !llvm::is_contained(Members, Diag);
      }))
    Names.push_back("cl-C" + std::to_string(Number));
  return Names;
}

unsigned clang::clWarningIDFromDiagGroup(diag::Group Group) {
  for (unsigned ID = 4000; ID != 6000; ++ID)
    for (diag::Group G : diagGroupsFromCLWarningID(ID))
      if (G == Group)
        return ID;
  return 0;
}

// CL-WARNING-DEFAULTS: decided from the /W1../W4 and /Wall survey of probe TUs
// and the uelike corpus against cl.exe (table in tasks/compat/13). Entries
// with level 0 are reported by clang only (or by cl.exe only when enabled by
// hand, see the id map above); a non-zero level is the cl.exe level of the
// matching warning. Parents come before their children.
static const CLWarningLevel CLLevels[] = {
    // Parents that are switched off while some children stay.
    {"parentheses", 4, nullptr, nullptr},
    {"enum-compare", 0, nullptr, nullptr},
    // Off: clang-only.
    {"array-bounds", 0, nullptr, nullptr},
    {"array-compare", 0, nullptr, nullptr},
    {"bitwise-instead-of-logical", 0, nullptr, nullptr},
    {"char-subscripts", 0, nullptr, nullptr},
    {"constant-logical-operand", 0, nullptr, nullptr},
    {"dangling-gsl", 0, nullptr, nullptr},
    {"delete-non-abstract-non-virtual-dtor", 0, nullptr, nullptr},
    {"deprecated-copy", 0, nullptr, nullptr},
    {"deprecated-literal-operator", 0, nullptr, nullptr},
    {"deprecated-this-capture", 0, nullptr, nullptr},
    {"deprecated-volatile", 0, nullptr, nullptr},
    {"dynamic-class-memaccess", 0, nullptr, nullptr},
    {"extern-initializer", 0, nullptr, nullptr},
    {"extra-tokens", 0, nullptr, nullptr},
    {"final-dtor-non-final-class", 0, nullptr, nullptr},
    {"inconsistent-missing-override", 0, nullptr, nullptr},
    {"int-in-bool-context", 0, nullptr, nullptr},
    {"invalid-offsetof", 0, nullptr, nullptr},
    {"microsoft-abstract", 0, nullptr, nullptr},
    {"microsoft-goto", 0, nullptr, nullptr},
    {"microsoft-include", 0, nullptr, nullptr},
    {"microsoft-pure-definition", 0, nullptr, nullptr},
    {"microsoft-sealed", 0, nullptr, nullptr},
    {"microsoft-string-literal-from-predefined", 0, nullptr, nullptr},
    {"microsoft-template", 0, nullptr, nullptr},
    {"microsoft-void-pseudo-dtor", 0, nullptr, nullptr},
    {"missing-braces", 0, nullptr, nullptr},
    {"missing-field-initializers", 0, nullptr, nullptr},
    {"nonportable-include-path", 0, nullptr, nullptr},
    {"nontrivial-memcall", 0, nullptr, nullptr},
    {"null-dereference", 0, nullptr, nullptr},
    {"null-pointer-arithmetic", 0, nullptr, nullptr},
    {"potentially-evaluated-expression", 0, nullptr, nullptr},
    {"pragma-once-outside-header", 0, nullptr, nullptr},
    {"range-loop-construct", 0, nullptr, nullptr},
    {"redundant-move", 0, nullptr, nullptr},
    {"self-assign", 0, nullptr, nullptr},
    {"self-move", 0, nullptr, nullptr},
    {"c++17-compat-mangling", 0, nullptr, nullptr},
    {"format-security", 0, nullptr, nullptr},
    {"sizeof-array-argument", 0, nullptr, nullptr},
    {"sizeof-array-div", 0, nullptr, nullptr},
    {"sizeof-pointer-memaccess", 0, nullptr, nullptr},
    {"string-plus-int", 0, nullptr, nullptr},
    {"tautological-compare", 0, nullptr, nullptr},
    {"undefined-var-template", 0, nullptr, nullptr},
    {"unevaluated-expression", 0, nullptr, nullptr},
    {"unnecessary-virtual-specifier", 0, nullptr, nullptr},
    {"unqualified-std-cast-call", 0, nullptr, nullptr},
    {"unused-but-set-parameter", 0, nullptr, nullptr},
    {"unused-but-set-variable", 0, nullptr, nullptr},
    {"unused-lambda-capture", 0, nullptr, nullptr},
    {"unused-local-typedef", 0, nullptr, nullptr},
    {"unused-private-field", 0, nullptr, nullptr},
    // /Zc:strictStrings (also from /permissive-) names the child group.
    {"writable-strings", 0, nullptr,
     "c++11-compat-deprecated-writable-strings"},
    // UE-NOISE: cl 14.51 is silent on these (measured on minimal repros; the
    // UnrealEditor build: cl 0 warnings, openrt 18256 + 1772 + 1743 + 686
    // + 26 + 6 of them).
    {"implicit-exception-spec-mismatch", 0, nullptr, nullptr},
    {"extra-qualification", 0, nullptr, nullptr},
    {"unused-comma-left-operand", 0, nullptr, nullptr},
    {"microsoft-unqualified-friend", 0, nullptr, nullptr},
    {"microsoft-cast", 0, nullptr, nullptr},
    {"invalid-unevaluated-string", 0, nullptr, nullptr},
    // UE-NOISE (r32): 'this' (or a reference's address) in a bool context;
    // cl is silent on 'this' and reports the address only as C4800 (off).
    {"undefined-bool-conversion", 0, nullptr, nullptr},
    // UE-MISSING-TYPENAME (r35): Dep::Name(args) taken as a cast, cl silent.
    {"typename-missing", 0, nullptr, nullptr},
    // UE-WD5054: cl has no counterpart of the ?: enum mismatch.
    {"deprecated-enum-compare-conditional", 0, nullptr, nullptr},
    // CL-DX-*: cl 19.44 is silent on these Microsoft extensions at /W4
    // (main-return-type: without /permissive-, see Clang.cpp).
    {"main-return-type", 0, nullptr, nullptr},
    // CL-NEW-RETURNS-NULL: an operator new returning 0 (and other nonnull
    // returns and arguments): cl 19.44 is silent at /W1../W4 (observed).
    {"nonnull", 0, nullptr, nullptr},
    {"new-returns-null", 0, nullptr, nullptr},
    // CL-C4191: a cast to another calling convention is C4191 only (off by
    // default); cl 19.44 x86 is silent at /W1../W4 without /w44191.
    {"cast-calling-convention", 0, nullptr, nullptr},
    // CL-UNINIT-CONST: an uninitialized local passed by const pointer or
    // const reference: cl 19.44 is silent at /W1../W4 (observed; C4700 only
    // for a read).
    {"uninitialized-const-pointer", 0, nullptr, nullptr},
    {"uninitialized-const-reference", 0, nullptr, nullptr},
    {"microsoft-typedef-access", 0, nullptr, nullptr},
    {"microsoft-explicit-instantiation-undefined", 0, nullptr, nullptr},
    // Off: the cl.exe counterpart is off by default (enable via /w<l><n>).
    {"cast-function-type-mismatch", 0, nullptr, nullptr},
    {"comment", 0, nullptr, nullptr},
    {"defaulted-function-deleted", 0, nullptr, nullptr},
    {"ignored-qualifiers", 0, nullptr, nullptr},
    {"microsoft-enum-forward-reference", 0, nullptr, nullptr},
    {"microsoft-extra-qualification", 0, nullptr, nullptr},
    {"overloaded-virtual", 0, nullptr, nullptr},
    {"pessimizing-move", 0, nullptr, nullptr},
    {"reorder-ctor", 0, nullptr, nullptr},
    {"switch", 0, nullptr, nullptr},
    // Children of "parentheses".
    {"bitwise-conditional-parentheses", 0, nullptr, nullptr},
    {"bitwise-op-parentheses", 0, nullptr, nullptr},
    {"dangling-else", 0, nullptr, nullptr},
    {"logical-not-parentheses", 0, nullptr, nullptr},
    {"logical-op-parentheses", 0, nullptr, nullptr},
    {"overloaded-shift-op-parentheses", 0, nullptr, nullptr},
    {"parentheses-equality", 0, nullptr, nullptr},
    {"shift-op-parentheses", 3, "parentheses", nullptr},
    // CL-PRECEDENCE: a & b == c, C4554 level 3.
    {"microsoft-precedence-bitwise-rel", 3, "parentheses", nullptr},
    // Child of "enum-compare".
    {"deprecated-enum-compare", 4, "enum-compare", nullptr},
    // Kept from the cl.exe level of the matching warning.
    // UE-C4717: cl reports the recursive call by default (level 1: fires
    // with no /W flag and at /W1../W4, silent at /W0). The group is
    // DefaultIgnore and -Wall only reaches it through -Wmost, so Enable.
    {"infinite-recursion", 1, nullptr, nullptr, true},
    {"constant-conversion", 2, nullptr, nullptr},
    {"delete-incomplete", 2, nullptr, nullptr},
    {"implicit-const-int-float-conversion", 2, nullptr, nullptr},
    {"integer-overflow", 2, nullptr, nullptr},
    {"literal-conversion", 2, nullptr, nullptr},
    // CL-C4056: level 2 (cl 19.44: silent at /W1, reported at /W2).
    {"microsoft-float-constant-overflow", 2, nullptr, nullptr},
    {"mismatched-tags", 2, nullptr, nullptr},
    // UE-C5046: cl is silent at /W0../W1 and reports from /W2 (measured).
    {"undefined-internal", 2, nullptr, nullptr},
    {"deprecated-declarations", 3, nullptr, nullptr},
    {"division-by-zero", 3, nullptr, nullptr},
    {"empty-body", 3, nullptr, nullptr},
    {"implicit-function-declaration", 3, nullptr, nullptr},
    {"inline-new-delete", 3, nullptr, nullptr},
    {"sign-compare", 3, nullptr, nullptr},
    // CL-SIGN-COMPARE: C4018 and C4389; -W[no-]sign-compare names both.
    {"microsoft-sign-compare-relational", 3, "sign-compare", "sign-compare",
     true},
    {"microsoft-sign-compare-equality", 4, "sign-compare", "sign-compare",
     true},
    {"unknown-attributes", 3, nullptr, nullptr},
    // C4649 and C5222: level 3; C4359, C4848: level 1; C4324: level 4.
    {"microsoft-attribute-ignored-context", 3, nullptr, nullptr},
    {"microsoft-carries-dependency-ignored", 3, nullptr, nullptr},
    {"microsoft-reserved-attribute-name", 3, nullptr, nullptr},
    {"microsoft-alignas-underaligned", 1, nullptr, nullptr},
    {"microsoft-no-unique-address", 1, nullptr, nullptr},
    // CL-C-WARNINGS: C4133 and C4047 (also C4090, a child), level 1.
    {"incompatible-pointer-types", 1, nullptr, nullptr},
    {"int-conversion", 1, nullptr, nullptr},
    {"microsoft-padded-alignas", 4, nullptr, nullptr},
    // CL-C4121: level 4 (cl 19.44: silent at /W3).
    {"microsoft-packing-sensitive-alignment", 4, nullptr, nullptr},
    {"microsoft-switch-no-labels", 3, nullptr, nullptr, true},
    {"microsoft-switch-only-default", 3, nullptr, nullptr, true},
    {"microsoft-zero-sized-array-member", 2, nullptr, nullptr, true},
    // CL-ENUM-CASE-RANGE: C4063, level 4.
    {"microsoft-switch-case-not-in-enum", 4, nullptr, nullptr},
    // CL-PRAGMA-DEPRECATED: C4995, level 3.
    {"microsoft-pragma-deprecated", 3, nullptr, nullptr},
    // CL-C4804: level 1.
    {"microsoft-unsafe-bool-operation", 1, nullptr, nullptr},
    // C4918, level 4.
    {"microsoft-pragma-optimize-list", 4, nullptr, nullptr},
    // CL-DOC: C4632 level 1, C4634 level 4, C4635, C4638, C4641 level 3
    // (cl 14.51; off in clang).
    {"microsoft-xml-doc-file", 1, nullptr, nullptr, true},
    {"microsoft-xml-doc-target", 4, nullptr, nullptr, true},
    {"microsoft-xml-doc-badly-formed", 3, nullptr, nullptr, true},
    {"microsoft-xml-doc-unknown-ref", 3, nullptr, nullptr, true},
    {"microsoft-xml-doc-ambiguous-ref", 3, nullptr, nullptr, true},
    // CL-ASAN-NO-DEBUG-INFO: C5072, level 1 (off in clang).
    {"microsoft-asan-no-debug-info", 1, nullptr, nullptr, true},
    // CL-HEADER-UNITS: C5210 and C5058, level 1.
    {"microsoft-header-unit-reference", 1, nullptr, nullptr},
    {"microsoft-header-unit-file", 1, nullptr, nullptr},
    {"unused-label", 3, nullptr, nullptr},
    {"unused-variable", 3, nullptr, nullptr},
    // C4189, level 4.
    {"microsoft-unused-initialized-variable", 4, nullptr, "unused-variable"},
    // CL-DX-EXPLICIT-INST-UNDEFINED: C4661, level 1.
    {"microsoft-explicit-instantiation-undefined-member", 1, nullptr, nullptr},
    // CL-DX-PERMISSIVE / CL-DX-CAST-RVALUE-REF: C4238, level 4.
    {"address-of-temporary", 4, nullptr, nullptr},
    {"microsoft-rvalue-cast-to-reference", 4, nullptr, nullptr},
    // CL-DX-REF-BINDING: C4239, level 4.
    {"microsoft-reference-binding", 4, nullptr, nullptr},
    // CL-DX-NONPOD-VARARG: C4840, level 4.
    {"microsoft-non-pod-varargs", 4, nullptr, nullptr},
    {"bitfield-constant-conversion", 4, nullptr, nullptr},
    {"compare-distinct-pointer-types", 4, nullptr, nullptr},
    {"delete-abstract-non-virtual-dtor", 4, nullptr, nullptr},
    {"deprecated-comma-subscript", 4, nullptr, nullptr},
    {"deprecated-enum-enum-conversion", 4, nullptr, nullptr},
    {"deprecated-anon-enum-enum-conversion", 4, nullptr, nullptr},
    {"deprecated-non-prototype", 4, nullptr, nullptr},
    {"implicit-int", 4, nullptr, nullptr},
    {"microsoft-anon-tag", 4, nullptr, nullptr},
    {"pointer-sign", 4, nullptr, nullptr},
    {"single-bit-bitfield-constant-conversion", 4, nullptr, nullptr},
    {"sometimes-uninitialized", 4, nullptr, nullptr},
    // CL-C4701-LOOP: cl's C4701 (level 4) also for a variable set only in a
    // loop body (for/while), clang's -Wconditional-uninitialized.
    {"conditional-uninitialized", 4, nullptr, nullptr, true},
    // CL-C4702: level 4, unreachable statements (after return, throw, a
    // [[noreturn]] call, for (;;)) and returns; not 'break'.
    {"unreachable-code", 4, nullptr, nullptr, true},
    {"unreachable-code-return", 4, nullptr, nullptr, true},
    {"unused-function", 4, nullptr, nullptr},
    {"unused-parameter", 4, nullptr, nullptr},
    // UE-C4244-SHORTEN: off by default in clang, cl level 3 (C4244, C4267).
    {"shorten-int64-to-32", 3, nullptr, nullptr, true},
    {"shorten-size-t", 3, nullptr, nullptr, true},
    // CL-C4244: the other conversions, at the level cl reports them.
    {"microsoft-float-int-conversion-loss", 2, nullptr, "float-conversion",
     true},
    {"microsoft-narrowing-conversion-loss", 3, nullptr,
     "implicit-float-conversion", true},
    {"microsoft-int-conversion-loss", 4, nullptr, "implicit-int-conversion",
     true},
    // CL-SHADOW: C4456, C4457, C4458, C4459, level 4; off by default in clang.
    // cl is silent on a constructor parameter hiding a member.
    {"shadow", 4, nullptr, nullptr, true},
    {"shadow-field-in-constructor-modified", 0, nullptr, nullptr},
};

const CLWarningLevel *clang::clWarningLevels(unsigned &Count) {
  Count = sizeof(CLLevels) / sizeof(CLLevels[0]);
  return CLLevels;
}
