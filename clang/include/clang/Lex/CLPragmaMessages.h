//===--- CLPragmaMessages.h - #pragma message as in cl ----------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// CL-PRAGMA-MESSAGE: when, in which order and how often cl 19.44 (observed)
// prints the #pragma message texts of class definitions, templates and lambdas.
// Elsewhere a message is printed when it is read.
//
//  - Class definition: first the messages outside of the function bodies (those
//    of nested classes too), then the bodies; templates and members of class
//    templates before the others.
//  - Under /Zc:twoPhase- (the default without /permissive-): nothing of a
//    function template, the initializer of a variable template or of a static
//    data member of a class template; a class template in source order, without
//    the messages of __pragma and _Pragma (C++20: without those in its
//    functions).
//  - Instantiations print again: members of class templates and class bodies;
//    under /Zc:twoPhase- function templates and variables too.
//  - Under /Zc:twoPhase- before C++20 the body of a lambda counts twice.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_LEX_CLPRAGMAMESSAGES_H
#define LLVM_CLANG_LEX_CLPRAGMAMESSAGES_H

#include "clang/Basic/SourceLocation.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/STLFunctionalExtras.h"
#include "llvm/ADT/SmallVector.h"
#include <string>
#include <utility>
#include <vector>

namespace clang {

class Preprocessor;

class CLPragmaMessages {
public:
  enum RegionKind : uint8_t {
    /// The braces of a class definition; Templated: of a dependent one.
    RK_Class,
    /// A function defined in a class, or a function template; Templated: of a
    /// template or of a class template.
    RK_Body,
    /// The initializer of a templated variable or member.
    RK_Init,
    /// The body of a lambda; Single: it does not count twice.
    RK_Lambda
  };

  /// A part of the source with a message in it.
  struct Region {
    SourceLocation Begin, End;
    RegionKind Kind;
    bool Templated = false;
    bool FunctionTemplate = false;
    bool Single = false;
  };

  struct Message {
    SourceLocation Loc;
    std::string Text;
    /// From __pragma or _Pragma.
    bool Operator = false;
    /// The regions it is in (indices).
    SmallVector<unsigned, 3> Regions;
  };

  CLPragmaMessages(Preprocessor &PP) : PP(PP) {}

  /// No message is printed or kept (preprocessing only).
  void disable() { Disabled = true; }
  bool empty() const { return Messages.empty(); }

  /// A message was read: printed now unless held.
  void add(SourceLocation Loc, std::string Text, bool Operator);

  /// Around a class definition, a function template under /Zc:twoPhase- and the
  /// initializer of a templated variable: the messages are printed at the end,
  /// with what is known about the regions by then.
  void beginHold() {
    if (!Holds++)
      HoldStart = Messages.size();
  }
  void endHold();

  /// Around tokens that are parsed later, for an instantiation.
  void beginLateParse() { ++LateParses; }
  void endLateParse() { --LateParses; }

  /// \p Begin and \p End are the locations of the tokens around the region.
  void addRegion(Region R);

  /// A lambda body was parsed.
  void addLambda(SourceRange Braces, bool Generic, bool Nested, bool OnlyOnce);

  /// An instantiation of a function.
  void printFunction(SourceRange Range, bool IsLambda);
  /// An instantiation of a class.
  void printClass(SourceRange Braces);
  /// An instantiation of a variable defined at namespace scope.
  void printVariable(SourceLocation InitLoc, bool StaticMember);

  // For the AST file.
  ArrayRef<Message> messages() const { return Messages; }
  ArrayRef<Region> regions() const { return Regions; }
  /// The contents of a PCH; region numbers are those of \p R.
  void addFromAST(std::vector<Message> M, ArrayRef<Region> R);

private:
  using Indices = ArrayRef<unsigned>;

  bool isBefore(SourceLocation A, SourceLocation B) const;
  /// Whether the messages of templates are printed at their instantiation.
  bool isTwoPhaseOff() const;
  bool isCXX20() const;
  SmallVector<unsigned, 8> messagesIn(SourceRange R) const;
  const Region *outermost(const Message &M, SourceRange In,
                          llvm::function_ref<bool(const Region &)> Want) const;
  size_t chunk(Indices Msgs, size_t From, const Region *R) const;
  void print(const Message &M);
  void printSequence(Indices Msgs, SourceRange In, bool Definition,
                     bool InLambda);
  void printClassDefinition(Indices Msgs, SourceRange In, bool Definition);
  void printTemplatedClassTwoPhaseOff(Indices Msgs, SourceRange In);
  void printInit(Indices Msgs, SourceRange In);

  Preprocessor &PP;
  /// In the order of the translation unit.
  std::vector<Message> Messages;
  std::vector<Region> Regions;
  bool Disabled = false;
  unsigned Holds = 0;
  unsigned LateParses = 0;
  size_t HoldStart = 0;
};

} // namespace clang

#endif // LLVM_CLANG_LEX_CLPRAGMAMESSAGES_H
