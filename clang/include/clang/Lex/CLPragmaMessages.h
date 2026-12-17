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
//    templates before the others. The lambdas of the default arguments of a
//    member function defined in a class template print again after its body.
//    (Constructor: those of __pragma and _Pragma print there only.)
//  - Under /Zc:twoPhase- (the default without /permissive-): nothing of a
//    function template, the initializer of a variable template or of a static
//    data member of a class template; a class template in source order, without
//    the messages of __pragma and _Pragma (C++20: without those in its
//    functions), but with those in default arguments of member functions.
//  - Before C++20 under /Zc:twoPhase-: the #pragma messages between the '=' and
//    the first token of the initializer of a variable template, a member
//    variable template or a static data member defined out of its class
//    template are printed at the definition only, the others at each
//    instantiation only (cl 19.51, F50; not for an initializer in parentheses).
//  - Instantiations print again: members of class templates and class bodies;
//    under /Zc:twoPhase- function templates and variables too, in C++20 those
//    with a parameter pack for the first instantiation only.
//  - Under /Zc:twoPhase- before C++20 the body of a lambda counts twice, but
//    not where cl has read it only once (Parser::CLMessageOnceLoc) and, in
//    C++17, in function templates with a parameter pack and in the static data
//    members of class templates with one.
//
// Not derived: which lambdas of a default argument or member initializer with
// several of them print at the instantiation of the class and which at its use;
// messages outside of lambdas in the initializer of a member variable template;
// abbreviated function templates; messages after a syntax error; the other
// lambdas of a condition or an expression statement that begins with a
// functional cast (cl: once those in parentheses; twice a bare one and those
// after && or ?:), and those of a functional cast in parentheses; in C++14 the
// lambdas in function templates with a parameter pack; before C++20 those in
// member functions, friends and member variable templates of class templates
// with a parameter pack, and those of a static data member defined out of its
// class template; before C++20 generic lambdas in a variable template with a
// parameter pack, in a local class of a function template with one (also in its
// constructor default arguments), in a default argument of a member function
// and in a static member of a class template; in C++14 also one passed as an
// argument, in a braced initializer and in a constructor initializer of a
// template.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_LEX_CLPRAGMAMESSAGES_H
#define LLVM_CLANG_LEX_CLPRAGMAMESSAGES_H

#include "clang/Basic/SourceLocation.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/DenseSet.h"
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
    /// The initializer of a templated variable or member, or of a static data
    /// member in its class (StaticMember).
    RK_Init,
    /// The body of a lambda; Single: it does not count twice.
    RK_Lambda,
    /// A default argument of a function declared in a class template.
    RK_DefaultArg
  };

  /// A part of the source with a message in it.
  struct Region {
    SourceLocation Begin, End;
    RegionKind Kind;
    bool Templated = false;
    /// RK_Body, RK_Init: of a function or variable template.
    bool Template = false;
    bool Single = false;
    /// RK_Lambda: nor does it print at an instantiation (generic lambda).
    bool OnlyOnce = false;
    bool StaticMember = false;
    /// RK_DefaultArg: of a constructor, of a friend.
    bool Constructor = false;
    bool Friend = false;
    /// RK_DefaultArg: the end of the body of the function, if that is in the
    /// class.
    SourceLocation BodyEnd;
    /// RK_Init: the first token of the initializer of a template, after the '='
    /// (the '{' without one); invalid if in parentheses.
    SourceLocation InitBegin;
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

  /// The function declared from \p DeclBegin has a body in its class.
  void setDefaultArgBody(SourceLocation DeclBegin, SourceLocation BodyEnd);

  /// An instantiation of a function; \p Pack: of a template with a parameter
  /// pack.
  void printFunction(SourceRange Range, bool IsLambda, bool Pack);
  /// An instantiation of a class; \p Pack: of a class template with a parameter
  /// pack or of a class in one.
  void printClass(SourceRange Braces, bool Pack);
  /// An instantiation of a variable template or of a static data member defined
  /// out of its class. \p OfClassTemplate: a member of a class template.
  void printVariable(SourceLocation InitLoc, bool OfClassTemplate, bool Pack);

  // For the AST file.
  ArrayRef<Message> messages() const { return Messages; }
  ArrayRef<Region> regions() const { return Regions; }
  /// The templates with a parameter pack printed once, in source order.
  SmallVector<SourceLocation, 4> printedPacks() const;
  /// The contents of a PCH; region numbers are those of \p R.
  void addFromAST(std::vector<Message> M, ArrayRef<Region> R,
                  ArrayRef<SourceLocation> Packs);

private:
  using Indices = ArrayRef<unsigned>;

  bool isBefore(SourceLocation A, SourceLocation B) const;
  /// Whether the messages of templates are printed at their instantiation.
  bool isTwoPhaseOff() const;
  bool isCXX17() const;
  bool isCXX20() const;
  SmallVector<unsigned, 8> messagesIn(SourceRange R) const;
  const Region *outermost(const Message &M, SourceRange In,
                          llvm::function_ref<bool(const Region &)> Want) const;
  bool isInLambda(const Message &M, SourceRange In) const;
  size_t chunk(Indices Msgs, size_t From, const Region *R) const;
  void print(const Message &M);
  void printSequence(Indices Msgs, SourceRange In, bool Definition,
                     bool InLambda);
  void printClassDefinition(Indices Msgs, SourceRange In, bool Definition);
  void printTemplatedClassTwoPhaseOff(Indices Msgs, SourceRange In);
  void printInit(Indices Msgs, const Region &Init);

  Preprocessor &PP;
  /// In the order of the translation unit.
  std::vector<Message> Messages;
  std::vector<Region> Regions;
  /// The templates with a parameter pack printed once.
  llvm::SmallDenseSet<SourceLocation, 4> PrintedPacks;
  bool Disabled = false;
  unsigned Holds = 0;
  unsigned LateParses = 0;
  size_t HoldStart = 0;
};

} // namespace clang

#endif // LLVM_CLANG_LEX_CLPRAGMAMESSAGES_H
