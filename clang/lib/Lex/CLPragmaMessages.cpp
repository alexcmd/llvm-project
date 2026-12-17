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

bool CLPragmaMessages::isCXX17() const { return PP.getLangOpts().CPlusPlus17; }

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
  R.OnlyOnce = OnlyOnce;
  addRegion(R);
  // Read once already.
  if (isTwoPhaseOff() && !isCXX20() && !R.Single && !Nested && !Holds &&
      !LateParses)
    printSequence(messagesIn(Braces), Braces, /*Definition=*/true,
                  /*InLambda=*/true);
}

void CLPragmaMessages::setDefaultArgBody(SourceLocation DeclBegin,
                                         SourceLocation BodyEnd) {
  if (Messages.empty() || DeclBegin.isInvalid())
    return;
  // They were the last ones, but for the lambdas in them.
  for (Region &R : llvm::reverse(Regions)) {
    if (!isBefore(DeclBegin, R.Begin))
      break;
    if (R.Kind == RK_DefaultArg)
      R.BodyEnd = BodyEnd;
  }
}

SmallVector<SourceLocation, 4> CLPragmaMessages::printedPacks() const {
  SmallVector<SourceLocation, 4> Result(PrintedPacks.begin(),
                                        PrintedPacks.end());
  llvm::sort(Result);
  return Result;
}

void CLPragmaMessages::addFromAST(std::vector<Message> M, ArrayRef<Region> R,
                                  ArrayRef<SourceLocation> Packs) {
  PrintedPacks.insert(Packs.begin(), Packs.end());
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

bool CLPragmaMessages::isInLambda(const Message &M, SourceRange In) const {
  return outermost(M, In, [](const Region &R) { return R.Kind == RK_Lambda; });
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
      return R.Kind == RK_Body ? TwoPhaseOff && R.Template
                               : R.Kind != RK_DefaultArg;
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
    case RK_DefaultArg:
      break;
    case RK_Class:
      if (TwoPhaseOff && R->Templated)
        printTemplatedClassTwoPhaseOff(Part, Range);
      else
        printClassDefinition(Part, Range, Definition);
      break;
    case RK_Init:
      if (Definition)
        printInit(Part, *R);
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
  // What is printed after the rest, in the order of At.
  struct Deferred {
    const Region *R;
    SourceLocation At;
    SmallVector<unsigned, 4> Msgs;
  };
  SmallVector<Deferred, 8> Bodies;
  for (size_t I = 0; I != Msgs.size();) {
    const Message &M = Messages[Msgs[I]];
    const Region *R = outermost(M, In, [&](const Region &R) {
      switch (R.Kind) {
      case RK_Body:
        return true;
      case RK_Init:
      case RK_DefaultArg:
        return Definition;
      case RK_Class:
        return R.Templated && TwoPhaseOff;
      case RK_Lambda:
        return false;
      }
      llvm_unreachable("unknown region");
    });
    if (!R) {
      print(M);
      ++I;
      continue;
    }
    size_t E = chunk(Msgs, I, R);
    Indices Part = Msgs.slice(I, E - I);
    I = E;
    SourceRange Range(R->Begin, R->End);
    if (R->Kind == RK_Class) {
      printTemplatedClassTwoPhaseOff(Part, Range);
    } else if (R->Kind == RK_Init && R->StaticMember && !R->Template) {
      printSequence(Part, Range, Definition, /*InLambda=*/false);
    } else if (R->Kind == RK_DefaultArg) {
      SmallVector<unsigned, 4> InLambda;
      for (unsigned J : Part) {
        const bool Lambda = isInLambda(Messages[J], Range);
        if (Lambda)
          InLambda.push_back(J);
        if (!Lambda || !R->Constructor || !Messages[J].Operator)
          print(Messages[J]);
      }
      if (R->BodyEnd.isValid() && !InLambda.empty())
        Bodies.push_back({R, R->BodyEnd, std::move(InLambda)});
    } else if (!TwoPhaseOff || R->Kind != RK_Body || !R->Template) {
      Bodies.push_back({R, R->Begin, {Part.begin(), Part.end()}});
    }
  }
  llvm::stable_sort(Bodies, [&](const Deferred &A, const Deferred &B) {
    if (A.R->Templated != B.R->Templated)
      return A.R->Templated;
    return isBefore(A.At, B.At);
  });
  for (const Deferred &D : Bodies) {
    SourceRange Range(D.R->Begin, D.R->End);
    if (D.R->Kind == RK_Init)
      printInit(D.Msgs, *D.R);
    else
      printSequence(D.Msgs, Range, Definition, /*InLambda=*/false);
  }
}

void CLPragmaMessages::printTemplatedClassTwoPhaseOff(Indices Msgs,
                                                      SourceRange In) {
  SmallVector<unsigned, 4> Last;
  for (unsigned I : Msgs) {
    const Message &M = Messages[I];
    auto IsIn = [&](auto Want) { return outermost(M, In, Want) != nullptr; };
    if (IsIn([](const Region &R) { return R.Kind == RK_Body && R.Template; }))
      continue;
    const bool InBody = IsIn([](const Region &R) { return R.Kind == RK_Body; });
    if (const Region *Init = outermost(
            M, In, [](const Region &R) { return R.Kind == RK_Init; })) {
      if (!isCXX20())
        continue;
      if (isInLambda(M, SourceRange(Init->Begin, Init->End))) {
        // Of a static member: at the instantiation only.
        if (!Init->StaticMember)
          Last.push_back(I);
        continue;
      }
    }
    if (const Region *Arg = outermost(
            M, In, [](const Region &R) { return R.Kind == RK_DefaultArg; });
        Arg && !InBody) {
      if (!Arg->Constructor && !Arg->Friend) {
        print(M);
        continue;
      }
      if (Arg->Constructor && M.Operator &&
          isInLambda(M, SourceRange(Arg->Begin, Arg->End)))
        continue;
    }
    if (M.Operator && (!isCXX20() || InBody))
      continue;
    print(M);
  }
  for (unsigned I : Last)
    print(Messages[I]);
}

/// The definition of a templated variable or member: the messages outside of
/// lambdas first; under /Zc:twoPhase- only those, and before C++20 only the
/// #pragma directives in front of the initializer (in parentheses: those of one
/// without lambdas).
void CLPragmaMessages::printInit(Indices Msgs, const Region &Init) {
  const SourceRange In(Init.Begin, Init.End);
  auto InLambda = [&](unsigned I) { return isInLambda(Messages[I], In); };
  if (isTwoPhaseOff() && !isCXX20()) {
    if (Init.InitBegin.isValid()) {
      for (unsigned I : Msgs)
        if (!Messages[I].Operator && isBefore(Messages[I].Loc, Init.InitBegin))
          print(Messages[I]);
      return;
    }
    if (llvm::none_of(Msgs, InLambda))
      for (unsigned I : Msgs)
        if (!Messages[I].Operator)
          print(Messages[I]);
    return;
  }
  for (unsigned I : Msgs)
    if (!InLambda(I))
      print(Messages[I]);
  if (isTwoPhaseOff())
    return;
  for (unsigned I : Msgs)
    if (InLambda(I))
      print(Messages[I]);
}

void CLPragmaMessages::printFunction(SourceRange Range, bool IsLambda,
                                     bool Pack) {
  SmallVector<unsigned, 8> Msgs = messagesIn(Range);
  if (Msgs.empty())
    return;
  Pack = Pack && isTwoPhaseOff();
  if (Pack && isCXX20() && !PrintedPacks.insert(Range.getBegin()).second)
    return;
  // A generic lambda where a lambda does not count twice: only when read.
  if (IsLambda && llvm::any_of(Messages[Msgs[0]].Regions, [&](unsigned I) {
        return Regions[I].OnlyOnce && Regions[I].Begin == Range.getBegin();
      }))
    return;
  printSequence(Msgs, Range, /*Definition=*/false,
                /*InLambda=*/IsLambda || (Pack && isCXX17()));
}

void CLPragmaMessages::printClass(SourceRange Braces, bool Pack) {
  // Not those of its functions, member templates and nested classes.
  SmallVector<unsigned, 8> Msgs = messagesIn(Braces);
  for (size_t I = 0; I != Msgs.size();) {
    const Message &M = Messages[Msgs[I]];
    const Region *R = outermost(M, Braces, [](const Region &R) {
      return R.Kind == RK_Body || R.Kind == RK_Class ||
             (R.Kind == RK_Init && R.StaticMember) ||
             (R.Kind == RK_DefaultArg && R.Friend);
    });
    if (!R) {
      print(M);
      ++I;
      continue;
    }
    size_t E = chunk(Msgs, I, R);
    if (R->Kind == RK_DefaultArg || (R->Kind == RK_Init && !R->Template))
      printSequence(Indices(Msgs).slice(I, E - I),
                    SourceRange(R->Begin, R->End), /*Definition=*/false,
                    /*InLambda=*/Pack && R->Kind == RK_Init && isCXX17());
    I = E;
  }
}

void CLPragmaMessages::printVariable(SourceLocation InitLoc,
                                     bool OfClassTemplate, bool Pack) {
  if (!isTwoPhaseOff() && !OfClassTemplate)
    return;
  Pack = Pack && isTwoPhaseOff() && !OfClassTemplate;
  for (const Region &R : Regions) {
    if (R.Kind != RK_Init || !isBefore(InitLoc, R.End) ||
        (R.InitBegin.isValid() ? isBefore(InitLoc, R.InitBegin)
                               : !isBefore(R.Begin, InitLoc)))
      continue;
    SourceRange Range(R.Begin, R.End);
    SmallVector<unsigned, 8> Msgs = messagesIn(Range);
    // All of them, or those in lambdas only.
    auto InLambda = [&](unsigned I) { return isInLambda(Messages[I], Range); };
    if (!isTwoPhaseOff() || isCXX20())
      llvm::erase_if(Msgs, [&](unsigned I) { return !InLambda(I); });
    if (isTwoPhaseOff() && !isCXX20()) {
      if (R.InitBegin.isValid())
        llvm::erase_if(Msgs, [&](unsigned I) {
          return isBefore(Messages[I].Loc, R.InitBegin);
        });
      else if (llvm::none_of(Msgs, InLambda))
        return;
    }
    if (Pack && isCXX20() && !PrintedPacks.insert(R.Begin).second)
      return;
    // With a parameter pack a lambda does not count twice.
    printSequence(Msgs, Range, /*Definition=*/false, /*InLambda=*/Pack);
    return;
  }
}
