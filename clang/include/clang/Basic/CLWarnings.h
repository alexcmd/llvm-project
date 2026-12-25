//===--- CLWarnings.h - Maps some cl.exe warning ids  -----------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_BASIC_CLWARNINGS_H
#define LLVM_CLANG_BASIC_CLWARNINGS_H

#include "llvm/ADT/SmallVector.h"
#include <optional>
#include <string>

namespace clang {

class DiagnosticIDs;

namespace diag {
enum class Group;
}

/// For cl.exe warning IDs that cleany map to clang diagnostic groups,
/// returns the corresponding group. Else, returns an empty Optional.
std::optional<diag::Group> diagGroupFromCLWarningID(unsigned);

/// Every group a cl.exe warning id stands for: the one above plus the groups
/// clang splits the same cl situation into (C5054: enum-enum arithmetic, named
/// or anonymous, and enum comparison). Empty when unmapped.
llvm::SmallVector<diag::Group, 4> diagGroupsFromCLWarningID(unsigned);

/// The number cl.exe gives to the diagnostic \p DiagID (CLDiagCodes.def), 0 if
/// none was measured. \p Text: cl's text, a diagnostic format over the same
/// arguments, or null. See clDiagnosticCode (clang/Frontend) for the
/// diagnostics that have several numbers.
unsigned clDiagCode(unsigned DiagID, const char *&Text);
inline unsigned clDiagCode(unsigned DiagID) {
  const char *Text;
  return clDiagCode(DiagID, Text);
}

/// The diagnostics cl's warning \p Number stands for: those CLDiagCodes.def
/// gives this number, and the members of the groups the number maps to that
/// have no number. What is printed as another warning is never among them.
void clWarningDiags(const DiagnosticIDs &IDs, unsigned Number,
                    llvm::SmallVectorImpl<unsigned> &Diags);

/// The -W names that stand for clWarningDiags(\p Number) together: the mapped
/// groups if they hold nothing with another number, and "cl-C<number>"
/// (ProcessWarningOptions) where the groups do not do. Empty when unmapped.
llvm::SmallVector<std::string, 4> clWarningOptionNames(const DiagnosticIDs &IDs,
                                                       unsigned Number);

/// Whether #pragma warning takes \p Number (cl 14.51); C4616 if not. Numbers
/// below 1000 stand for 4000 + n.
inline bool isCLPragmaWarningNumber(int Number) {
  return (Number > 0 && Number < 1000) || (Number > 4000 && Number < 8000) ||
         (Number >= 20000 && Number < 40000);
}

/// CL-PRAGMA-WARNING-EXACT: what #pragma warning(error : n) and
/// (default : n) act on in cl mode: clang groups (\p Groups) and single
/// diagnostics of broader groups (\p Diags) that fire in exactly the cases
/// cl's warning n does (cl 19.44, observed), and cl's level of n (\p Level,
/// what default turns n on at, off-by-default warnings included). False when
/// no exact match is known: error and default then leave n alone, since the
/// broader groups would turn code that cl accepts into errors.
bool exactDiagsFromCLWarningID(unsigned ID, unsigned &Level,
                               llvm::SmallVectorImpl<diag::Group> &Groups,
                               llvm::SmallVectorImpl<unsigned> &Diags);

/// The diagnostics #pragma warning(error : \p Number) and (default : ...) act
/// on: those of exactDiagsFromCLWarningID and those CLDiagCodes.def gives the
/// number, without the ones that are another warning in cl. False when there
/// are none or the level of the number is not known.
bool clExactWarningDiags(const DiagnosticIDs &IDs, unsigned Number,
                         unsigned &Level,
                         llvm::SmallVectorImpl<unsigned> &Diags);

/// CL-ANALYZE: whether \p DiagID is a finding of cl /analyze, and its C6xxx
/// number (0: cl has no number for it).
std::optional<unsigned> clAnalysisWarningID(unsigned DiagID);

/// The numbers cl gives to the warnings of its code analysis (/wd, /we and /wo
/// take them, /w<l> does not).
inline bool isCLAnalysisWarningNumber(unsigned ID) {
  return (ID > 6000 && ID < 7000) || (ID > 20000 && ID < 40000);
}

/// The cl.exe warning id of a diagnostic group (the lowest id mapping to
/// exactly this group), 0 if none.
unsigned clWarningIDFromDiagGroup(diag::Group);

/// CL-WARNING-DEFAULTS: a clang warning group that clang-cl turns on (by
/// default, -Wall or -Wextra) and the lowest cl.exe /W level that reports the
/// same situation. Level 0: cl.exe has no on-by-default counterpart, so the
/// group stays off at /W0../W4 (still available as -W<group>, /clang:-W<group>
/// or through a mapped /w<l><n>). Parent: a group listed earlier whose -Wno-
/// also switches this one off, so it is switched back on when kept. Also: a
/// related group name; the user naming it keeps the entry out, too.
struct CLWarningLevel {
  const char *Group;
  unsigned Level;
  const char *Parent;
  const char *Also;
  /// The group is off by default in clang: turn it on from this level.
  bool Enable = false;
};

/// The clang-only warnings clang-cl gates by /W level, parents first.
const CLWarningLevel *clWarningLevels(unsigned &Count);

} // end namespace clang

#endif // LLVM_CLANG_BASIC_CLWARNINGS_H
