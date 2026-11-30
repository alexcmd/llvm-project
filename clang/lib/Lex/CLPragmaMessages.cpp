//===--- CLPragmaMessages.cpp - #pragma message as in cl ------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "clang/Lex/CLPragmaMessages.h"
#include "clang/Basic/LangOptions.h"
#include "clang/Basic/SourceManager.h"
#include "clang/Lex/LexDiagnostic.h"
#include "clang/Lex/Preprocessor.h"
#include "llvm/ADT/STLExtras.h"

using namespace clang;

bool CLPragmaMessages::isBefore(SourceLocation A, SourceLocation B) const {
  return PP.getSourceManager().isBeforeInTranslationUnit(A, B);
}

bool CLPragmaMessages::isTwoPhaseOff() const {
  return PP.getLangOpts().DelayedTemplateParsing;
}

bool CLPragmaMessages::isCXX20() const { return PP.getLangOpts().CPlusPlus20; }

void CLPragmaMessages::print(const Message &M) {
  PP.Diag(M.Loc, diag::remark_cl_pragma_message) << M.Text;
}

void CLPragmaMessages::add(SourceLocation Loc, std::string Text,
                           bool Operator) {
  if (Disabled)
    return;
  Messages.push_back({Loc, std::move(Text), Operator, {}});
  if (!Holds)
    print(Messages.back());
}

void CLPragmaMessages::endHold() {
  assert(Holds && "no hold");
  if (--Holds || HoldStart == Messages.size())
    return;
  SmallVector<unsigned, 8> Msgs;
  for (size_t I = HoldStart; I != Messages.size(); ++I)
    Msgs.push_back(I);
  printSequence(Msgs, SourceRange(), /*Definition=*/true, /*InLambda=*/false);
}

SmallVector<unsigned, 8> CLPragmaMessages::messagesIn(SourceRange R) const {
  SmallVector<unsigned, 8> Result;
  if (Messages.empty() || R.isInvalid())
    return Result;
  auto It = llvm::partition_point(Messages, [&](const Message &M) {
    return !isBefore(R.getBegin(), M.Loc);
  });
  for (; It != Messages.end() && isBefore(It->Loc, R.getEnd()); ++It)
    Result.push_back(It - Messages.begin());
  return Result;
}

void CLPragmaMessages::addRegion(Region R) {
  if (Messages.empty() || R.Begin.isInvalid() || R.End.isInvalid())
    return;
  SmallVector<unsigned, 8> Msgs = messagesIn(SourceRange(R.Begin, R.End));
  if (Msgs.empty())
    return;
  for (unsigned I : Msgs)
    Messages[I].Regions.push_back(Regions.size());
  Regions.push_back(R);
}

void CLPragmaMessages::addLambda(SourceRange Braces, bool Generic, bool Nested,
                                 bool OnlyOnce) {
  if (Messages.empty())
    return;
  Region R{Braces.getBegin(), Braces.getEnd(), RK_Lambda};
  R.Single = Generic || OnlyOnce;
  addRegion(R);
  // Read once already.
  if (isTwoPhaseOff() && !isCXX20() && !R.Single && !Nested && !Holds &&
      !LateParses)
    printSequence(messagesIn(Braces), Braces, /*Definition=*/true,
                  /*InLambda=*/true);
}

void CLPragmaMessages::addFromAST(std::vector<Message> M, ArrayRef<Region> R) {
  for (Message &Msg : M)
    for (unsigned &I : Msg.Regions)
      I += Regions.size();
  llvm::append_range(Regions, R);
  HoldStart += M.size();
  Messages.insert(Messages.begin(), std::make_move_iterator(M.begin()),
                  std::make_move_iterator(M.end()));
}

/// The outermost wanted region around the message that begins in \p In
/// (invalid: anywhere).
const CLPragmaMessages::Region *CLPragmaMessages::outermost(
    const Message &M, SourceRange In,
    llvm::function_ref<bool(const Region &)> Want) const {
  const Region *Best = nullptr;
  for (unsigned I : M.Regions) {
    const Region &R = Regions[I];
    if (Want(R) && (In.isInvalid() || isBefore(In.getBegin(), R.Begin)) &&
        (!Best || isBefore(R.Begin, Best->Begin)))
      Best = &R;
  }
  return Best;
}

/// The end of the messages in \p R.
size_t CLPragmaMessages::chunk(Indices Msgs, size_t From,
                               const Region *R) const {
  size_t To = From + 1;
  while (To != Msgs.size() &&
         llvm::is_contained(Messages[Msgs[To]].Regions,
                            static_cast<unsigned>(R - Regions.data())))
    ++To;
  return To;
}

void CLPragmaMessages::printSequence(Indices Msgs, SourceRange In,
                                     bool Definition, bool InLambda) {
  const bool TwoPhaseOff = Definition && isTwoPhaseOff();
  for (size_t I = 0; I != Msgs.size();) {
    const Message &M = Messages[Msgs[I]];
    const Region *R = outermost(M, In, [&](const Region &R) {
      return R.Kind != RK_Body || (TwoPhaseOff && R.FunctionTemplate);
    });
    if (!R) {
      print(M);
      ++I;
      continue;
    }
    size_t E = chunk(Msgs, I, R);
    Indices Part = Msgs.slice(I, E - I);
    SourceRange Range(R->Begin, R->End);
    I = E;
    switch (R->Kind) {
    case RK_Body:
      break;
    case RK_Class:
      if (TwoPhaseOff && R->Templated)
        printTemplatedClassTwoPhaseOff(Part, Range);
      else
        printClassDefinition(Part, Range, Definition);
      break;
    case RK_Init:
      if (Definition)
        printInit(Part, Range);
      else
        printSequence(Part, Range, Definition, InLambda);
      break;
    case RK_Lambda: {
      bool Twice = isTwoPhaseOff() && !isCXX20() && !R->Single && !InLambda;
      printSequence(Part, Range, Definition, /*InLambda=*/true);
      if (Twice)
        printSequence(Part, Range, Definition, /*InLambda=*/true);
      break;
    }
    }
  }
}

void CLPragmaMessages::printClassDefinition(Indices Msgs, SourceRange In,
                                            bool Definition) {
  const bool TwoPhaseOff = Definition && isTwoPhaseOff();
  SmallVector<std::pair<const Region *, Indices>, 8> Bodies;
  for (size_t I = 0; I != Msgs.size();) {
    const Message &M = Messages[Msgs[I]];
    const Region *R = outermost(M, In, [&](const Region &R) {
      return R.Kind == RK_Body || (R.Kind == RK_Init && Definition) ||
             (R.Kind == RK_Class && R.Templated && TwoPhaseOff);
    });
    if (!R) {
      print(M);
      ++I;
      continue;
    }
    size_t E = chunk(Msgs, I, R);
    Indices Part = Msgs.slice(I, E - I);
    I = E;
    if (R->Kind == RK_Class)
      printTemplatedClassTwoPhaseOff(Part, SourceRange(R->Begin, R->End));
    else if (!TwoPhaseOff || !R->FunctionTemplate)
      Bodies.push_back({R, Part});
  }
  llvm::stable_sort(Bodies, [](const auto &A, const auto &B) {
    return A.first->Templated > B.first->Templated;
  });
  for (const auto &[R, Part] : Bodies) {
    SourceRange Range(R->Begin, R->End);
    if (R->Kind == RK_Init)
      printInit(Part, Range);
    else
      printSequence(Part, Range, Definition, /*InLambda=*/false);
  }
}

void CLPragmaMessages::printTemplatedClassTwoPhaseOff(Indices Msgs,
                                                      SourceRange In) {
  SmallVector<unsigned, 4> Last;
  for (unsigned I : Msgs) {
    const Message &M = Messages[I];
    auto IsIn = [&](auto Want) { return outermost(M, In, Want) != nullptr; };
    if (IsIn([](const Region &R) { return R.FunctionTemplate; }))
      continue;
    if (const Region *Init = outermost(
            M, In, [](const Region &R) { return R.Kind == RK_Init; })) {
      if (!isCXX20())
        continue;
      if (outermost(M, SourceRange(Init->Begin, Init->End),
                    [](const Region &R) { return R.Kind == RK_Lambda; })) {
        Last.push_back(I);
        continue;
      }
    }
    if (M.Operator &&
        (!isCXX20() || IsIn([](const Region &R) { return R.Kind == RK_Body; })))
      continue;
    print(M);
  }
  for (unsigned I : Last)
    print(Messages[I]);
}

/// The definition of a templated variable or member: the messages outside of
/// lambdas first; under /Zc:twoPhase- only those, and none before C++20.
void CLPragmaMessages::printInit(Indices Msgs, SourceRange In) {
  if (isTwoPhaseOff() && !isCXX20())
    return;
  auto InLambda = [&](unsigned I) {
    return outermost(Messages[I], In, [](const Region &R) {
             return R.Kind == RK_Lambda;
           }) != nullptr;
  };
  for (unsigned I : Msgs)
    if (!InLambda(I))
      print(Messages[I]);
  if (isTwoPhaseOff())
    return;
  for (unsigned I : Msgs)
    if (InLambda(I))
      print(Messages[I]);
}

void CLPragmaMessages::printFunction(SourceRange Range, bool IsLambda) {
  printSequence(messagesIn(Range), Range, /*Definition=*/false, IsLambda);
}

void CLPragmaMessages::printClass(SourceRange Braces) {
  // Not those of its functions and nested classes.
  for (unsigned I : messagesIn(Braces))
    if (!outermost(Messages[I], Braces, [](const Region &R) {
          return R.Kind == RK_Body || R.Kind == RK_Class;
        }))
      print(Messages[I]);
}

void CLPragmaMessages::printVariable(SourceLocation InitLoc,
                                     bool StaticMember) {
  if (!isTwoPhaseOff() && !StaticMember)
    return;
  for (const Region &R : Regions) {
    if (R.Kind != RK_Init || !isBefore(R.Begin, InitLoc) ||
        !isBefore(InitLoc, R.End))
      continue;
    SourceRange Range(R.Begin, R.End);
    SmallVector<unsigned, 8> Msgs = messagesIn(Range);
    // All of them, or those in lambdas only.
    if (!isTwoPhaseOff() || isCXX20())
      llvm::erase_if(Msgs, [&](unsigned I) {
        return !outermost(Messages[I], Range,
                          [](const Region &R) { return R.Kind == RK_Lambda; });
      });
    printSequence(Msgs, Range, /*Definition=*/false, /*InLambda=*/false);
    return;
  }
}
