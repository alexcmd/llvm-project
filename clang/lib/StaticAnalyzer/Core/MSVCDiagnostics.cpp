//===--- MSVCDiagnostics.cpp - Findings and log of cl /analyze --*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// CL-ANALYZE: reports the findings of the analyzer as clang-cl /analyze does.
// They are ordinary warnings (warn_cl_analysis*), so that /wd, /we, /WX and
// #pragma warning act on them, and go to the log file, which has the form of
// cl's (XML, or SARIF with /analyze:log:format:sarif).
//
// A finding has one of cl's C6xxx numbers only if cl 14.51 reports that number
// on the same line for the same reason (observed); any other has none and names
// the checker instead.
//
//===----------------------------------------------------------------------===//

#include "clang/AST/ASTContext.h"
#include "clang/AST/Decl.h"
#include "clang/AST/DynamicRecursiveASTVisitor.h"
#include "clang/AST/Expr.h"
#include "clang/AST/Mangle.h"
#include "clang/Analysis/MacroExpansionContext.h"
#include "clang/Analysis/PathDiagnostic.h"
#include "clang/Basic/CLWarnings.h"
#include "clang/Basic/FileManager.h"
#include "clang/Basic/SourceManager.h"
#include "clang/CrossTU/CrossTranslationUnit.h"
#include "clang/Lex/Preprocessor.h"
#include "clang/StaticAnalyzer/Core/PathDiagnosticConsumers.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/ADT/StringSwitch.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/FormatVariadic.h"
#include "llvm/Support/IOSandbox.h"
#include "llvm/Support/JSON.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/raw_ostream.h"

using namespace clang;
using namespace ento;

namespace {

/// Looks in the body of a function for the expression a report points to.
class ReportedExprFinder : public ConstDynamicRecursiveASTVisitor {
public:
  // Out-of-bound access: the range of the accessed expression.
  SourceRange Access;
  bool FoundAccess = false;
  bool IsWrite = false;
  // Reallocation: where the call starts.
  SourceLocation Realloc;
  bool OverwritesArgument = false;

  bool VisitArraySubscriptExpr(const ArraySubscriptExpr *E) override {
    FoundAccess |= isAccess(E);
    return true;
  }
  bool VisitUnaryOperator(const UnaryOperator *E) override {
    FoundAccess |= E->getOpcode() == UO_Deref && isAccess(E);
    return true;
  }
  bool VisitBinaryOperator(const BinaryOperator *E) override {
    if (E->getOpcode() != BO_Assign)
      return true;
    // a[i] = x and a[i].m = x; a compound assignment reads first, for cl too.
    const Expr *Target = E->getLHS()->IgnoreParenImpCasts();
    while (const auto *ME = dyn_cast<MemberExpr>(Target)) {
      if (ME->isArrow())
        break;
      Target = ME->getBase()->IgnoreParenImpCasts();
    }
    IsWrite |= isAccess(Target);

    // p = realloc(p, n), with or without a cast.
    const auto *Call = dyn_cast<CallExpr>(E->getRHS()->IgnoreParenCasts());
    if (Call && Realloc.isValid() && Call->getBeginLoc() == Realloc &&
        Call->getNumArgs() != 0) {
      const ValueDecl *To = getNamed(E->getLHS());
      OverwritesArgument |= To && To == getNamed(Call->getArg(0));
    }
    return true;
  }

private:
  bool isAccess(const Expr *E) const {
    return Access.isValid() && E->getSourceRange() == Access;
  }
  static const ValueDecl *getNamed(const Expr *E) {
    E = E->IgnoreParenCasts();
    if (const auto *DRE = dyn_cast<DeclRefExpr>(E))
      return DRE->getDecl();
    // Members of the same object: this->p, or s.p with one s.
    if (const auto *ME = dyn_cast<MemberExpr>(E))
      if (isa<CXXThisExpr>(ME->getBase()->IgnoreParenImpCasts()))
        return ME->getMemberDecl();
    return nullptr;
  }
};

struct Step {
  std::string File;
  unsigned Line = 0;
  unsigned Column = 0;
  bool IsBranch = false;
  std::string Text;
};

struct Finding {
  std::string Code; // "6011", or the name of the checker
  bool HasNumber = false;
  bool IsError = false;
  std::string Checker;
  std::string Text;
  std::string Function;
  std::string Decorated;
  unsigned FunctionLine = 0;
  Step Where;
  std::vector<Step> Path;
};

class MSVCDiagnostics : public PathDiagnosticConsumer {
  std::string LogFile;
  const Preprocessor &PP;
  DiagnosticsEngine &Engine;

public:
  MSVCDiagnostics(StringRef LogFile, const Preprocessor &PP)
      : LogFile(LogFile.str()), PP(PP), Engine(PP.getDiagnostics()) {}

  StringRef getName() const override { return "MSVCDiagnostics"; }
  bool supportsLogicalOpControlFlow() const override { return true; }
  bool supportsCrossFileDiagnostics() const override { return true; }
  PathGenerationScheme getGenerationScheme() const override { return Minimal; }

  void FlushDiagnosticsImpl(std::vector<const PathDiagnostic *> &PDs,
                            FilesMade *) override;

private:
  static unsigned getNumber(const PathDiagnostic &PD);
  Step makeStep(FullSourceLoc Loc) const;
  Finding makeFinding(const PathDiagnostic &PD, unsigned Number) const;
  void writeLog(ArrayRef<Finding> Findings);
  std::string makeXML(ArrayRef<Finding> Findings, StringRef Old) const;
  std::string makeSARIF(ArrayRef<Finding> Findings, StringRef Old) const;
};

} // namespace

/// cl's number for \p PD, 0 if it has none.
unsigned MSVCDiagnostics::getNumber(const PathDiagnostic &PD) {
  const StringRef Checker = PD.getCheckerName();
  const StringRef Type = PD.getBugType();

  // C6001: a value that was never written; cl also says so of memory that was
  // released.
  if (Checker.starts_with("core.uninitialized.") ||
      Checker == "core.UndefinedBinaryOperatorResult")
    return 6001;
  if (Checker == "core.NullDereference")
    return llvm::StringSwitch<unsigned>(Type)
        .Case("Dereference of null pointer", 6011)
        .Case("Dereference of undefined pointer value", 6001)
        .Default(0);
  if (Checker == "core.NonNullParamChecker")
    return Type == "Dereference of null pointer" ? 6011 : 0;
  // cl says nothing about a member function called through a null pointer.
  if (Checker == "core.CallAndMessage")
    return llvm::StringSwitch<unsigned>(Type)
        .Case("Called function pointer is null (null dereference)", 6011)
        .Cases({"Called function pointer is an uninitialized pointer value",
                "Called C++ object pointer is uninitialized",
                "Uninitialized argument value"},
               6001)
        .Default(0);
  if ((Checker == "unix.Malloc" || Checker == "cplusplus.NewDelete") &&
      (Type == "Use-after-free" || Type == "Double free"))
    return 6001;

  const Decl *D = PD.getDeclWithIssue();
  const Stmt *Body = D ? D->getBody() : nullptr;
  if (!Body)
    return 0;

  // C6308: p = realloc(p, n) loses the block if realloc fails. Other leaks have
  // no number.
  if (Checker == "unix.Malloc" && Type == "Memory leak") {
    SourceLocation Call;
    bool Failed = false;
    for (const auto &Piece : PD.path.flatten(/*ShouldFlattenMacros=*/true)) {
      if (Piece->getString() == "Attempt to reallocate memory")
        Call = Piece->getLocation().asLocation();
      else if (Piece->getString() == "Reallocation failed")
        Failed = true;
    }
    if (!Failed || Call.isInvalid())
      return 0;
    ReportedExprFinder Finder;
    Finder.Realloc = Call;
    Finder.TraverseStmt(Body);
    return Finder.OverwritesArgument ? 6308 : 0;
  }

  // C6385 reads and C6386 writes outside of an object.
  if (Checker == "security.ArrayBound") {
    ReportedExprFinder Finder;
    // The last event is the report itself.
    for (const auto &Piece : PD.path.flatten(/*ShouldFlattenMacros=*/true))
      if (isa<PathDiagnosticEventPiece>(Piece.get()) &&
          !Piece->getRanges().empty())
        Finder.Access = Piece->getRanges().front();
    Finder.TraverseStmt(Body);
    if (Finder.IsWrite)
      return 6386;
    return Finder.FoundAccess ? 6385 : 0;
  }
  return 0;
}

Step MSVCDiagnostics::makeStep(FullSourceLoc Loc) const {
  Step S;
  const SourceManager &SM = PP.getSourceManager();
  const PresumedLoc PLoc = SM.getPresumedLoc(SM.getExpansionLoc(Loc));
  if (PLoc.isInvalid())
    return S;
  SmallString<256> Path(PLoc.getFilename());
  SM.getFileManager().makeAbsolutePath(Path);
  llvm::sys::path::remove_dots(Path, /*remove_dot_dot=*/true);
  llvm::sys::path::native(Path);
  S.File = std::string(Path);
  S.Line = PLoc.getLine();
  S.Column = PLoc.getColumn();
  return S;
}

Finding MSVCDiagnostics::makeFinding(const PathDiagnostic &PD,
                                     unsigned Number) const {
  Finding F;
  F.Checker = PD.getCheckerName().str();
  F.HasNumber = Number != 0;
  F.Code = Number ? llvm::utostr(Number) : F.Checker;
  F.Text = PD.getShortDescription().str();
  F.Where = makeStep(PD.getLocation().asLocation());
  if (const auto *ND = dyn_cast_or_null<NamedDecl>(PD.getDeclWithIssue())) {
    F.Function = ND->getQualifiedNameAsString();
    F.FunctionLine =
        makeStep(FullSourceLoc(ND->getLocation(), PP.getSourceManager())).Line;
    if (const auto *FD = dyn_cast<FunctionDecl>(ND);
        FD && !FD->isDependentContext())
      F.Decorated = ASTNameGenerator(FD->getASTContext()).getName(FD);
  }
  for (const auto &Piece : PD.path.flatten(/*ShouldFlattenMacros=*/true)) {
    // Notes and pop-ups are not on the path.
    if (isa<PathDiagnosticNotePiece, PathDiagnosticPopUpPiece>(Piece.get()))
      continue;
    Step S = makeStep(Piece->getLocation().asLocation());
    if (!S.Line)
      continue;
    S.IsBranch = isa<PathDiagnosticControlFlowPiece>(Piece.get());
    S.Text = Piece->getString().str();
    F.Path.push_back(std::move(S));
  }
  return F;
}

void MSVCDiagnostics::FlushDiagnosticsImpl(
    std::vector<const PathDiagnostic *> &PDs, FilesMade *) {
  const DiagnosticOptions &Opts = Engine.getDiagnosticOptions();
  std::vector<Finding> Findings;
  for (const PathDiagnostic *PD : PDs) {
    const SourceManager &SM = PP.getSourceManager();
    const SourceLocation Loc =
        SM.getExpansionLoc(PD->getLocation().asLocation());
    // Inlined into the analyzed function from a header of the toolchain.
    if (Engine.isSkippedByMSAnalyze(Loc))
      continue;

    const unsigned Number = getNumber(*PD);
    const unsigned DiagID = Number == 6001   ? diag::warn_cl_analysis_6001
                            : Number == 6011 ? diag::warn_cl_analysis_6011
                            : Number == 6308 ? diag::warn_cl_analysis_6308
                            : Number == 6385 ? diag::warn_cl_analysis_6385
                            : Number == 6386 ? diag::warn_cl_analysis_6386
                                             : diag::warn_cl_analysis;
    // Off: neither shown nor in the log.
    const DiagnosticsEngine::Level Level =
        Engine.getDiagnosticLevel(DiagID, Loc);
    if (Level == DiagnosticsEngine::Ignored)
      continue;

    Finding F = makeFinding(*PD, Number);
    F.IsError = Level >= DiagnosticsEngine::Error;
    if (Opts.MSAnalyzeQuiet) {
      Findings.push_back(std::move(F));
      continue;
    }

    std::string Message = F.Text;
    if (!Number)
      Message += " [" + F.Checker + "]";
    // The lines of the path in the file of the finding, in its order.
    SmallVector<unsigned, 8> Lines;
    for (const Step &S : F.Path)
      if (S.File == F.Where.File && !llvm::is_contained(Lines, S.Line))
        Lines.push_back(S.Line);
    for (size_t I = 0; I != Lines.size(); ++I)
      Message += (I ? ", " : " : Lines: ") + llvm::utostr(Lines[I]);
    Engine.Report(Loc, DiagID) << Message;
    Findings.push_back(std::move(F));

    // cl /WX stops at the first finding.
    if (Level == DiagnosticsEngine::Warning && Engine.getWarningsAsErrors())
      break;
  }
  writeLog(Findings);
}

void MSVCDiagnostics::writeLog(ArrayRef<Finding> Findings) {
  if (LogFile.empty())
    return;
  const DiagnosticOptions &Opts = Engine.getDiagnosticOptions();
  // The log is a side output like /showIncludes: outside the cc1 sandbox.
  auto BypassSandbox = llvm::sys::sandbox::scopedDisable();
  // One log for all sources (/analyze:log<file>).
  std::string Old;
  if (Opts.MSAnalyzeAppend)
    if (auto Buffer = llvm::MemoryBuffer::getFile(LogFile))
      Old = (*Buffer)->getBuffer().str();
  const std::string Text =
      Opts.MSAnalyzeSarif ? makeSARIF(Findings, Old) : makeXML(Findings, Old);

  std::error_code EC;
  llvm::raw_fd_ostream OS(LogFile, EC, llvm::sys::fs::OF_None);
  if (!EC) {
    OS << Text;
    OS.close();
    EC = OS.error();
    OS.clear_error();
  }
  if (EC)
    Engine.Report(diag::err_cl_analysis_log) << LogFile << EC.message();
}

static std::string escapeXML(StringRef S) {
  std::string Out;
  llvm::raw_string_ostream OS(Out);
  llvm::printHTMLEscaped(S, OS);
  return Out;
}

std::string MSVCDiagnostics::makeXML(ArrayRef<Finding> Findings,
                                     StringRef Old) const {
  std::string Out;
  llvm::raw_string_ostream OS(Out);
  auto Line = [&](unsigned Indent, const Twine &Text) {
    OS.indent(Indent) << Text << "\r\n";
  };
  auto Element = [&](unsigned Indent, StringRef Name, const Twine &Value) {
    Line(Indent, "<" + Name + ">" + escapeXML(Value.str()) + "</" + Name + ">");
  };
  // The name and the directory with its separator; the column counts from 0.
  auto Place = [&](unsigned Indent, const Step &S) {
    const StringRef Name = llvm::sys::path::filename(S.File);
    Element(Indent, "FILEPATH", StringRef(S.File).drop_back(Name.size()));
    Element(Indent, "FILENAME", Name);
    Element(Indent, "LINE", Twine(S.Line));
    Element(Indent, "COLUMN", Twine(S.Column ? S.Column - 1 : 0));
  };

  constexpr llvm::StringLiteral End = "</DEFECTS>";
  Old = Old.rtrim();
  if (Old.consume_back(End))
    OS << (Old = Old.rtrim());
  else
    OS << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\r\n<DEFECTS>";
  if (!Findings.empty())
    OS << "\r\n";
  for (const Finding &F : Findings) {
    Line(2, "<DEFECT>");
    Line(4, "<SFA>");
    Place(6, F.Where);
    Line(4, "</SFA>");
    Element(4, "DEFECTCODE", F.Code);
    Element(4, "DESCRIPTION", F.Text);
    Element(4, "FUNCTION", F.Function);
    Element(4, "DECORATED", F.Decorated);
    Element(4, "FUNCLINE", Twine(F.FunctionLine));
    Element(4, "PROBABILITY", "1");
    Element(4, "RANK", "4");
    Line(4, "<CATEGORY>");
    Element(6, "RULECATEGORY", F.Checker);
    Line(4, "</CATEGORY>");
    Line(4, "<PATH>");
    for (size_t I = 0; I != F.Path.size(); ++I) {
      const Step &S = F.Path[I];
      Line(6, "<SFA>");
      Place(8, S);
      Line(8, "<KEYEVENT>");
      Element(10, "ID", Twine(I + 1));
      Element(10, "KIND", S.IsBranch ? "branch" : "usage");
      Element(10, "IMPORTANCE", I + 1 == F.Path.size() ? "Essential" : "Full");
      Element(10, "MESSAGE", S.Text);
      Line(8, "</KEYEVENT>");
      Line(6, "</SFA>");
    }
    Line(4, "</PATH>");
    Line(2, "</DEFECT>");
  }
  // A log that was continued without a finding stays as it was.
  if (Findings.empty() && !Old.empty() && Old.ends_with("</DEFECT>"))
    OS << "\r\n";
  OS << End << "\r\n";
  return Out;
}

static std::string makeFileURI(StringRef File) {
  std::string Out = File.starts_with("/") ? "file://" : "file:///";
  for (unsigned char C : File) {
    if (C == '\\')
      Out += '/';
    else if (llvm::isAlnum(C) || StringRef("-._~/:").contains(C))
      Out += C;
    else
      Out += "%" + llvm::utohexstr(C, /*LowerCase=*/false, /*Width=*/2);
  }
  return Out;
}

std::string MSVCDiagnostics::makeSARIF(ArrayRef<Finding> Findings,
                                       StringRef Old) const {
  using namespace llvm::json;
  auto Text = [](StringRef S) { return Object{{"text", fixUTF8(S)}}; };
  auto Place = [](const Step &S) {
    return Object{
        {"artifactLocation", Object{{"uri", makeFileURI(S.File)}}},
        {"region", Object{{"startLine", S.Line}, {"startColumn", S.Column}}}};
  };

  Array Results;
  for (const Finding &F : Findings) {
    Array Steps;
    for (const Step &S : F.Path)
      Steps.push_back(
          Object{{"location", Object{{"physicalLocation", Place(S)},
                                     {"message", Text(S.Text)}}}});
    Object Location{{"physicalLocation", Place(F.Where)}};
    if (!F.Function.empty())
      Location["logicalLocations"] =
          Array{Object{{"fullyQualifiedName", fixUTF8(F.Function)},
                       {"decoratedName", fixUTF8(F.Decorated)},
                       {"kind", "function"}}};
    Results.push_back(Object{
        {"ruleId", (F.HasNumber ? "C" : "") + F.Code},
        {"level", F.IsError ? "error" : "warning"},
        {"message", Text(F.Text)},
        {"locations", Array{std::move(Location)}},
        {"codeFlows",
         Array{Object{{"threadFlows",
                       Array{Object{{"locations", std::move(Steps)}}}}}}}});
  }

  const SourceManager &SM = PP.getSourceManager();
  const Step Main = makeStep(
      FullSourceLoc(SM.getLocForStartOfFile(SM.getMainFileID()), SM));
  Object Run{
      {"tool",
       Object{{"driver", Object{{"name", "openrt"},
                                {"shortDescription",
                                 Text("openrt C/C++ code analysis")}}}}},
      {"invocations", Array{Object{{"executionSuccessful", true}}}},
      {"artifacts",
       Array{Object{{"location", Object{{"uri", makeFileURI(Main.File)}}},
                    {"roles", Array{"analysisTarget"}}}}},
      {"results", std::move(Results)}};

  // A run for each source.
  Array Runs;
  if (!Old.empty()) {
    if (llvm::Expected<Value> Parsed = parse(Old)) {
      if (Object *Log = Parsed->getAsObject())
        if (Array *OldRuns = Log->getArray("runs"))
          Runs = std::move(*OldRuns);
    } else {
      llvm::consumeError(Parsed.takeError());
    }
  }
  Runs.push_back(std::move(Run));
  Value Log = Object{{"version", "2.1.0"},
                     {"$schema",
                      "https://schemastore.azurewebsites.net/schemas/json/"
                      "sarif-2.1.0-rtm.5.json"},
                     {"runs", std::move(Runs)}};
  return llvm::formatv("{0:2}\n", Log).str();
}

void ento::createMSVCDiagnosticConsumer(
    PathDiagnosticConsumerOptions, PathDiagnosticConsumers &C,
    const std::string &Prefix, const Preprocessor &PP,
    const cross_tu::CrossTranslationUnitContext &,
    const MacroExpansionContext &) {
  C.emplace_back(new MSVCDiagnostics(Prefix, PP));
}
