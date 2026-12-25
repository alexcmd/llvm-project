//===--- CLTimeReport.cpp - The report of cl /d1reportTime ----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// CL-TIME-REPORTS: see CLTimeReport.h.
//
//===----------------------------------------------------------------------===//

#include "clang/Sema/CLTimeReport.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Decl.h"
#include "clang/AST/PrettyPrinter.h"
#include "clang/Basic/CharInfo.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/Support/Format.h"
#include "llvm/Support/raw_ostream.h"
#include <algorithm>

using namespace clang;

void CLTimeReport::begin(Section S, const void *Key, std::string Name) {
  SectionData &D = Sections[S];
  D.Open.push_back({Key, D.Entries.size()});
  Entry &E = D.Entries.emplace_back();
  E.Name = std::move(Name);
  E.Depth = D.Open.size() - 1;
  E.Start = Clock::now();
}

void CLTimeReport::end(Section S, const void *Key) {
  const Clock::time_point Now = Clock::now();
  SectionData &D = Sections[S];
  auto It = llvm::find_if(llvm::reverse(D.Open),
                          [&](const auto &Open) { return Open.first == Key; });
  if (It == D.Open.rend())
    return;
  const size_t First = std::distance(It, D.Open.rend()) - 1;
  for (size_t I = First, E = D.Open.size(); I != E; ++I) {
    Entry &Closed = D.Entries[D.Open[I].second];
    Closed.Time = Now - Closed.Start;
  }
  D.Open.truncate(First);
}

void CLTimeReport::print(raw_ostream &OS, StringRef EndOfLine) const {
  static constexpr const char *Titles[] = {
      "Include Headers:", "Class Definitions:", "Function Definitions:"};
  constexpr size_t MaxTop = 100;
  auto Seconds = [](Clock::duration Time) {
    return llvm::format("%.6fs", std::chrono::duration<double>(Time).count());
  };
  for (auto [Title, D] : llvm::zip_equal(Titles, Sections)) {
    OS << Title << EndOfLine << "\tCount: " << D.Entries.size() << EndOfLine;
    std::vector<const Entry *> Top;
    Clock::duration Total{};
    for (const Entry &E : D.Entries) {
      OS << "\t\t";
      for (unsigned I = 0; I != E.Depth; ++I)
        OS << '\t';
      OS << E.Name << ": " << Seconds(E.Time) << EndOfLine;
      if (E.Depth == 0) {
        Top.push_back(&E);
        Total += E.Time;
      }
    }
    OS << EndOfLine;
    if (!Top.empty()) {
      llvm::stable_sort(Top, [](const Entry *A, const Entry *B) {
        return A->Time > B->Time;
      });
      if (Top.size() > MaxTop)
        Top.resize(MaxTop);
      OS << "\tTop " << Top.size() << " (top-level only):" << EndOfLine;
      for (const Entry *E : Top)
        OS << "\t\t" << E->Name << ": " << Seconds(E->Time) << EndOfLine;
      OS << EndOfLine;
    }
    OS << "\tTotal: " << Seconds(Total) << EndOfLine;
  }
}

std::string CLTimeReport::getName(const FunctionDecl *FD) {
  std::string Name = FD->getQualifiedNameAsString();
  // cl writes "operator +".
  if (FD->getDeclName().getNameKind() == DeclarationName::CXXOperatorName) {
    const size_t Pos = Name.rfind("operator");
    const size_t End = Pos + StringRef("operator").size();
    if (Pos != std::string::npos && End < Name.size() &&
        !isAsciiIdentifierContinue(Name[End]) && Name[End] != ' ')
      Name.insert(End, " ");
  }
  return Name;
}

std::string CLTimeReport::getName(const NamedDecl *Class) {
  std::string Name;
  llvm::raw_string_ostream OS(Name);
  Class->getNameForDiagnostic(OS, Class->getASTContext().getPrintingPolicy(),
                              /*Qualified=*/true);
  return Name;
}
