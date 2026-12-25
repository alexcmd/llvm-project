//===--- CLDiagnosticCode.h - cl.exe numbers of diagnostics -----*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_FRONTEND_CLDIAGNOSTICCODE_H
#define LLVM_CLANG_FRONTEND_CLDIAGNOSTICCODE_H

namespace clang {

class Diagnostic;
class LangOptions;

/// The number cl.exe gives to \p Info: the row of CLDiagCodes.def, decided
/// further by the arguments and the source text where cl has several numbers
/// for one clang diagnostic. 0 if none was measured. \p Text is set to cl's
/// text (a diagnostic format over the arguments of \p Info) if the table has
/// one, else to null. \p LangOpts may be null.
unsigned clDiagnosticCode(const Diagnostic &Info, const LangOptions *LangOpts,
                          const char *&Text);

} // namespace clang

#endif // LLVM_CLANG_FRONTEND_CLDIAGNOSTICCODE_H
