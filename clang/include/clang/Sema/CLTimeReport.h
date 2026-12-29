//===--- CLTimeReport.h - The report of cl /d1reportTime --------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// CL-TIME-REPORTS: the time taken by each included file, class definition and
/// function definition, in the format of cl /d1reportTime (-fms-report-time).
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_SEMA_CLTIMEREPORT_H
#define LLVM_CLANG_SEMA_CLTIMEREPORT_H

#include "clang/Basic/LLVM.h"
#include "llvm/ADT/STLFunctionalExtras.h"
#include "llvm/ADT/SmallVector.h"
#include <array>
#include <chrono>
#include <string>
#include <vector>

namespace clang {
class FunctionDecl;
class NamedDecl;

class CLTimeReport {
public:
  enum Section { Includes, Classes, Functions };

  /// Starts an entry of \p S, inside the open entries of that section.
  void begin(Section S, const void *Key, std::string Name);

  /// Ends the innermost open entry of \p S for \p Key, and those left open
  /// inside it. Nothing if there is none.
  void end(Section S, const void *Key);

  /// Prints the three sections.
  void print(raw_ostream &OS, StringRef EndOfLine) const;

  static std::string getName(const FunctionDecl *FD);
  static std::string getName(const NamedDecl *Class);

private:
  using Clock = std::chrono::steady_clock;
  struct Entry {
    std::string Name;
    unsigned Depth;
    Clock::time_point Start;
    Clock::duration Time{};
  };
  struct SectionData {
    std::vector<Entry> Entries;
    SmallVector<std::pair<const void *, size_t>, 8> Open;
  };
  std::array<SectionData, 3> Sections;
};

/// An entry for the lifetime of the object, if there is a report.
class CLTimeReportScope {
  CLTimeReport *Report;
  CLTimeReport::Section S;
  const void *Key;

public:
  CLTimeReportScope(CLTimeReport *Report, CLTimeReport::Section S,
                    const void *Key, llvm::function_ref<std::string()> Name)
      : Report(Report), S(S), Key(Key) {
    if (Report)
      Report->begin(S, Key, Name());
  }
  ~CLTimeReportScope() {
    if (Report)
      Report->end(S, Key);
  }
  CLTimeReportScope(const CLTimeReportScope &) = delete;
  CLTimeReportScope &operator=(const CLTimeReportScope &) = delete;
};

} // namespace clang

#endif // LLVM_CLANG_SEMA_CLTIMEREPORT_H
