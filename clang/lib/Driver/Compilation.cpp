//===- Compilation.cpp - Compilation Task Implementation ------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "clang/Driver/Compilation.h"
#include "CompilerPDB.h"
#include "clang/Basic/LLVM.h"
#include "clang/Driver/Action.h"
#include "clang/Driver/CommonArgs.h"
#include "clang/Driver/Driver.h"
#include "clang/Driver/Job.h"
#include "clang/Driver/ToolChain.h"
#include "clang/Driver/Util.h"
#include "clang/Options/Options.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/Option/ArgList.h"
#include "llvm/Option/OptSpecifier.h"
#include "llvm/Option/Option.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/Format.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/ThreadPool.h"
#include "llvm/Support/Threading.h"
#include "llvm/Support/VirtualFileSystem.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/TargetParser/Triple.h"
#include <algorithm>
#include <cassert>
#include <chrono>
#include <optional>
#include <string>
#include <system_error>
#include <utility>

using namespace clang;
using namespace driver;
using namespace llvm::opt;

Compilation::Compilation(const Driver &D, const ToolChain &_DefaultToolChain,
                         InputArgList *_Args, DerivedArgList *_TranslatedArgs,
                         bool ContainsError)
    : TheDriver(D), DefaultToolChain(_DefaultToolChain), Args(_Args),
      TranslatedArgs(_TranslatedArgs), ContainsError(ContainsError) {
  // The offloading host toolchain is the default toolchain.
  OrderedOffloadingToolchains.insert(
      std::make_pair(Action::OFK_Host, &DefaultToolChain));
}

Compilation::~Compilation() {
  // Remove temporary files. This must be done before arguments are freed, as
  // the file names might be derived from the input arguments.
  if (!TheDriver.isSaveTempsEnabled() && !ForceKeepTempFiles)
    CleanupFileList(TempFiles);

  delete TranslatedArgs;
  delete Args;

  // Free any derived arg lists.
  for (auto Arg : TCArgs)
    if (Arg.second != TranslatedArgs)
      delete Arg.second;
}

const DerivedArgList &
Compilation::getArgsForToolChain(const ToolChain *TC, BoundArch BA,
                                 Action::OffloadKind DeviceOffloadKind) {
  if (!TC)
    TC = &DefaultToolChain;

  DerivedArgList *&Entry = TCArgs[{TC, BA, DeviceOffloadKind}];
  if (!Entry) {
    SmallVector<Arg *, 4> AllocatedArgs;
    DerivedArgList *OpenMPArgs = nullptr;
    // Translate OpenMP toolchain arguments provided via the -Xopenmp-target flags.
    if (DeviceOffloadKind == Action::OFK_OpenMP) {
      const ToolChain *HostTC = getSingleOffloadToolChain<Action::OFK_Host>();
      bool SameTripleAsHost = (TC->getTriple() == HostTC->getTriple());
      OpenMPArgs = TC->TranslateOpenMPTargetArgs(
          *TranslatedArgs, SameTripleAsHost, AllocatedArgs);
    }

    DerivedArgList *NewDAL = nullptr;
    if (!OpenMPArgs) {
      NewDAL = TC->TranslateXarchArgs(*TranslatedArgs, BA, DeviceOffloadKind,
                                      &AllocatedArgs);
    } else {
      NewDAL = TC->TranslateXarchArgs(*OpenMPArgs, BA, DeviceOffloadKind,
                                      &AllocatedArgs);
      if (!NewDAL)
        NewDAL = OpenMPArgs;
      else
        delete OpenMPArgs;
    }

    if (!NewDAL) {
      Entry = TC->TranslateArgs(*TranslatedArgs, BA, DeviceOffloadKind);
      if (!Entry)
        Entry = TranslatedArgs;
    } else {
      Entry = TC->TranslateArgs(*NewDAL, BA, DeviceOffloadKind);
      if (!Entry)
        Entry = NewDAL;
      else
        delete NewDAL;
    }

    // Add allocated arguments to the final DAL.
    for (auto *ArgPtr : AllocatedArgs)
      Entry->AddSynthesizedArg(ArgPtr);
  }

  return *Entry;
}

bool Compilation::CleanupFile(const char *File, bool IssueErrors) const {
  // FIXME: Why are we trying to remove files that we have not created? For
  // example we should only try to remove a temporary assembly file if
  // "clang -cc1" succeed in writing it. Was this a workaround for when
  // clang was writing directly to a .s file and sometimes leaving it behind
  // during a failure?

  // FIXME: If this is necessary, we can still try to split
  // llvm::sys::fs::remove into a removeFile and a removeDir and avoid the
  // duplicated stat from is_regular_file.

  // Don't try to remove files which we don't have write access to (but may be
  // able to remove), or non-regular files. Underlying tools may have
  // intentionally not overwritten them.
  if (!llvm::sys::fs::can_write(File) || !llvm::sys::fs::is_regular_file(File))
    return true;

  if (std::error_code EC = llvm::sys::fs::remove(File)) {
    // Failure is only failure if the file exists and is "regular". We checked
    // for it being regular before, and llvm::sys::fs::remove ignores ENOENT,
    // so we don't need to check again.

    if (IssueErrors)
      getDriver().Diag(diag::err_drv_unable_to_remove_file)
        << EC.message();
    return false;
  }
  return true;
}

bool Compilation::CleanupFileList(const llvm::opt::ArgStringList &Files,
                                  bool IssueErrors) const {
  bool Success = true;
  for (const auto &File: Files)
    Success &= CleanupFile(File, IssueErrors);
  return Success;
}

bool Compilation::CleanupFileMap(const ArgStringMap &Files,
                                 const JobAction *JA,
                                 bool IssueErrors) const {
  bool Success = true;
  for (const auto &File : Files) {
    // If specified, only delete the files associated with the JobAction.
    // Otherwise, delete all files in the map.
    if (JA && File.first != JA)
      continue;
    Success &= CleanupFile(File.second, IssueErrors);
  }
  return Success;
}

int Compilation::ExecuteCommand(const Command &C,
                                const Command *&FailingCommand,
                                bool LogOnly) const {
  if ((getDriver().CCPrintOptions ||
       getArgs().hasArg(options::OPT_v)) && !getDriver().CCGenDiagnostics) {
    raw_ostream *OS = &llvm::errs();
    std::unique_ptr<llvm::raw_fd_ostream> OwnedStream;

    // Follow gcc implementation of CC_PRINT_OPTIONS; we could also cache the
    // output stream.
    if (getDriver().CCPrintOptions &&
        !getDriver().CCPrintOptionsFilename.empty()) {
      std::error_code EC;
      OwnedStream.reset(new llvm::raw_fd_ostream(
          getDriver().CCPrintOptionsFilename, EC,
          llvm::sys::fs::OF_Append | llvm::sys::fs::OF_TextWithCRLF));
      if (EC) {
        getDriver().Diag(diag::err_drv_cc_print_options_failure)
            << EC.message();
        FailingCommand = &C;
        return 1;
      }
      OS = OwnedStream.get();
    }

    if (getDriver().CCPrintOptions)
      *OS << "[Logging clang options]\n";

    C.Print(*OS, "\n", /*Quote=*/getDriver().CCPrintOptions);
  }

  if (LogOnly)
    return 0;

  std::string Error;
  bool ExecutionFailed;
  int Res = C.Execute(Redirects, &Error, &ExecutionFailed);
  if (PostCallback)
    PostCallback(C, Res);
  if (!Error.empty()) {
    assert(Res && "Error string set with 0 result code!");
    getDriver().Diag(diag::err_drv_command_failure) << Error;
  }

  if (Res)
    FailingCommand = &C;

  return ExecutionFailed ? 1 : Res;
}

using FailingCommandList = SmallVectorImpl<std::pair<int, const Command *>>;

static bool ActionFailed(const Action *A,
                         const FailingCommandList &FailingCommands) {
  if (FailingCommands.empty())
    return false;

  // CUDA/HIP/SYCL can have the same input source code compiled multiple times
  // so do not compile again if there are already failures. It is OK to abort
  // the CUDA/HIP/SYCL pipeline on errors.
  if (A->isOffloading(Action::OFK_Cuda) || A->isOffloading(Action::OFK_HIP) ||
      A->isOffloading(Action::OFK_SYCL))
    return true;

  for (const auto &CI : FailingCommands)
    if (A == &(CI.second->getSource()))
      return true;

  for (const auto *AI : A->inputs())
    if (ActionFailed(AI, FailingCommands))
      return true;

  return false;
}

static bool ActionDependsOn(const Action *A, const Action *Other) {
  return A == Other || llvm::any_of(A->inputs(), [&](const Action *Input) {
           return ActionDependsOn(Input, Other);
         });
}

static bool ActionsAreIndependent(const Action *A, const Action *B) {
  return !ActionDependsOn(A, B) && !ActionDependsOn(B, A);
}

static bool CanRunInParallelOffloadJobGroup(const Command &Job) {
  return !Job.InProcess && !Job.PrintInputFilenames &&
         !Job.getBoundArch().empty() &&
         !Job.getOffloadDeviceParallelJobGroup().empty();
}

static bool SameParallelOffloadJobGroup(const Command &A, const Command &B) {
  return A.getOffloadDeviceParallelJobGroup() ==
         B.getOffloadDeviceParallelJobGroup();
}

static bool HasDistinctBoundArch(const Command &Candidate,
                                 ArrayRef<const Command *> Jobs) {
  BoundArch CandidateArch = Candidate.getBoundArch();
  return llvm::none_of(Jobs, [&](const Command *Job) {
    return Job->getBoundArch() == CandidateArch;
  });
}

static std::optional<llvm::ThreadPoolStrategy>
getParallelOffloadJobsStrategy(const ArgList &Args, unsigned NumJobs) {
  if (NumJobs < 2)
    return std::nullopt;

  auto OffloadJobs = tools::parseOffloadJobs(Args);
  if (!OffloadJobs.isValid())
    return std::nullopt;

  if (OffloadJobs.K == tools::OffloadJobsOpt::Kind::Jobserver)
    return llvm::jobserver_concurrency();

  if (OffloadJobs.NumThreads < 2)
    return std::nullopt;

  return llvm::hardware_concurrency(std::min(OffloadJobs.NumThreads, NumJobs));
}

struct ParallelJobResult {
  int Res = 0;
  bool ExecutionFailed = false;
  std::string Error;
};

struct ParallelOffloadJobGroupResult {
  size_t NumJobs = 0;
};

static std::optional<ParallelOffloadJobGroupResult>
tryExecuteParallelOffloadJobGroup(const Driver &D, const ArgList &Args,
                                  ArrayRef<std::optional<StringRef>> Redirects,
                                  const JobList::list_type &JobStorage,
                                  size_t StartIndex,
                                  FailingCommandList &FailingCommands) {
  const Command &Job = *JobStorage[StartIndex];
  if (!CanRunInParallelOffloadJobGroup(Job))
    return std::nullopt;

  SmallVector<const Command *, 4> ParallelJobs;
  for (size_t I = StartIndex; I < JobStorage.size(); ++I) {
    const Command &Candidate = *JobStorage[I];
    if (ActionFailed(&Candidate.getSource(), FailingCommands))
      break;

    if (!CanRunInParallelOffloadJobGroup(Candidate))
      break;

    if (!SameParallelOffloadJobGroup(Job, Candidate))
      break;

    if (!HasDistinctBoundArch(Candidate, ParallelJobs))
      break;

    if (!llvm::all_of(ParallelJobs, [&](const Command *Other) {
          return ActionsAreIndependent(&Candidate.getSource(),
                                       &Other->getSource());
        }))
      break;

    ParallelJobs.push_back(&Candidate);
  }

  std::optional<llvm::ThreadPoolStrategy> Strategy =
      getParallelOffloadJobsStrategy(Args, ParallelJobs.size());
  if (!Strategy)
    return std::nullopt;

  SmallVector<ParallelJobResult, 4> Results(ParallelJobs.size());
  llvm::DefaultThreadPool Pool(*Strategy);
  for (auto IndexedJob : llvm::enumerate(ParallelJobs)) {
    size_t Index = IndexedJob.index();
    const Command *ParallelJob = IndexedJob.value();
    Pool.async([&, Index, ParallelJob] {
      Results[Index].Res = ParallelJob->Execute(
          Redirects, &Results[Index].Error, &Results[Index].ExecutionFailed);
    });
  }
  Pool.wait();

  for (auto [Index, ParallelJob] : llvm::enumerate(ParallelJobs)) {
    ParallelJobResult &Result = Results[Index];
    if (!Result.Error.empty()) {
      assert(Result.Res && "Error string set with 0 result code!");
      D.Diag(diag::err_drv_command_failure) << Result.Error;
    }

    if (Result.Res) {
      FailingCommands.push_back(
          std::make_pair(Result.ExecutionFailed ? 1 : Result.Res, ParallelJob));
    }
  }

  return ParallelOffloadJobGroupResult{ParallelJobs.size()};
}

/// Whether a clang frontend job writes an output of its own to the standard
/// output.
static bool writesToStdout(const Command &Job) {
  const llvm::opt::ArgStringList &Args = Job.getArguments();
  for (size_t I = 0; I != Args.size(); ++I) {
    StringRef Arg = Args[I];
    if (Arg == "-") {
      // Not the standard input ("-main-file-name -", "-x <language> -"), and
      // cl echoes the name before the JSON.
      StringRef Last = I > 0 ? Args[I - 1] : "";
      if (Last == "-main-file-name" || Last == "-sourceDependencies-json" ||
          (I > 1 && StringRef(Args[I - 2]) == "-x"))
        continue;
      return true;
    }
    if (Arg.starts_with("-ast-dump") || Arg.starts_with("-ast-print") ||
        Arg.starts_with("-fdump-record-layouts") ||
        Arg.starts_with("-code-completion-at") ||
        llvm::is_contained({"-ast-list", "-dump-coverage-mapping",
                            "-dump-deserialized-decls", "-fdump-vtable-layouts",
                            "-ftime-trace=-", "-stats-file=-",
                            "-templight-dump"},
                           Arg))
      return true;
  }
  return false;
}

/// The end of a line cl prints: its output is text, llvm::outs() is binary.
static StringRef getCLEndOfLine(raw_ostream &OS) {
#ifdef _WIN32
  if (&OS == &llvm::outs())
    return "\r\n";
#endif
  return "\n";
}

/// Whether \p Job is a clang frontend job that stands for a compile of cl: not
/// the PCH job of /Yc, and not the object of a header unit, which is written
/// from the unit and not from the header.
static bool isCLCompile(const Command &Job) {
  const Action &Src = Job.getSource();
  if (StringRef(Job.getCreator().getName()) != "clang" ||
      Job.getInputInfos().empty() || !Job.getInputInfos()[0].isFilename() ||
      Job.getInputInfos()[0].getType() == types::TY_HeaderUnit)
    return false;
  return !isa<PrecompileJobAction>(Src) ||
         Src.getType() == types::TY_HeaderUnit;
}

/// CL-ANALYZE: whether \p Job is the analysis pass of /analyze that follows a
/// compile (Clang.cpp), not a compile of its own.
static bool isCLAnalysisPass(const Command &Job) {
  return llvm::any_of(Job.getArguments(), [](const char *Arg) {
    return StringRef(Arg) == "-fms-analyze";
  });
}

/// Whether cl would open its program database for \p Job: every compile, also
/// with /Zs, /Yc and /exportHeader, but no preprocessing.
static bool usesCLCompilerPDB(const Command &Job) {
  return StringRef(Job.getCreator().getName()) == "clang" &&
         isa<PrecompileJobAction, CompileJobAction, BackendJobAction,
             AssembleJobAction>(Job.getSource()) &&
         !Job.getInputInfos().empty() && !writesToStdout(Job);
}

/// CL-BD: cl /Bd prints the command line of each compiler pass between a
/// backquote and an apostrophe. Tools read the -D<macro> and "-I <dir>"
/// arguments of the front-end line: cl has its version and target macros there
/// (-D_MSC_VER=...), the /D and /I of the command line and the INCLUDE
/// directories as -I. Ours is the job's own command line in that spelling: -D
/// and -U joined with their value, every system include directory as "-I
/// <dir>" (in search order), and after -cc1 the version and target macros the
/// front end defines by itself (x64 as cl prints them). cl's second line for
/// its code generator has no counterpart: ours runs in the front-end job.
///
/// For the linker cl prints the arguments it passes in a response file, one on
/// a line, and then the command line, with the linker in quotes. The same here;
/// without a response file the command line has the arguments themselves.
static void printCLPass(const Command &Job, raw_ostream &OS) {
  const llvm::opt::ArgStringList &Args = Job.getArguments();
  if (isa<LinkJobAction>(Job.getSource())) {
    for (StringRef Arg : Args)
      OS << Arg << getCLEndOfLine(OS);
    OS << "`\"" << Job.getExecutable() << '"';
    if (StringRef File = Job.getResponseFileArgument(); !File.empty())
      OS << ' ' << File;
    else
      for (StringRef Arg : Args)
        OS << ' ' << Arg;
    OS << '\'' << getCLEndOfLine(OS);
    return;
  }
  const bool IsFrontend = StringRef(Job.getCreator().getName()) == "clang";
  OS << '`' << Job.getExecutable();
  for (size_t I = 0, E = Args.size(); I != E; ++I) {
    StringRef Arg = Args[I];
    if (IsFrontend && I + 1 != E) {
      if (Arg == "-D" || Arg == "-U") {
        OS << ' ' << Arg << Args[++I];
        continue;
      }
      if (Arg == "-isystem" || Arg == "-internal-isystem" ||
          Arg == "-internal-externc-isystem") {
        OS << " -I " << Args[++I];
        continue;
      }
    }
    OS << ' ' << Arg;
    if (IsFrontend && I == 0 && Arg == "-cc1") {
      for (const char *A : Args) {
        StringRef Version(A);
        llvm::VersionTuple VT;
        if (!Version.consume_front("-fms-compatibility-version=") ||
            VT.tryParse(Version))
          continue;
        const unsigned Full = VT.getMajor() * 10000000 +
                              VT.getMinor().value_or(0) * 100000 +
                              VT.getSubminor().value_or(0);
        OS << " -D_MSC_VER=" << Full / 100000 << " -D_MSC_FULL_VER=" << Full
           << " -D_MSC_BUILD=0";
        break;
      }
      const llvm::Triple &T = Job.getCreator().getToolChain().getTriple();
      if (T.getArch() == llvm::Triple::x86_64)
        OS << " -D_M_AMD64=100 -D_M_X64=100 -D_WIN64";
      if (T.isOSWindows())
        OS << " -D_WIN32";
    }
  }
  OS << '\'' << getCLEndOfLine(OS);
}

/// CL-TIME-REPORTS: the line cl /Bt and /Bt+ print after each compiler pass and
/// after the linker (14.51, observed):
///   time(<program>)=0.014s
///   time(<program>)=0.01372s < <start> - <end> > BB [<file>]
/// with one blank before "time". The second form is /Bt+: start and end are in
/// units of 100 ns, " BB" is only on the first compile of the command, <file> is
/// the source, or the image for the linker. cl has a line for each of its two
/// passes; ours run in one job, which has one line. Preprocessing has none.
static void printCLTime(const Command &Job, bool Plus, bool First,
                        std::chrono::steady_clock::time_point Start,
                        std::chrono::steady_clock::time_point End,
                        raw_ostream &OS) {
  const bool IsLink = isa<LinkJobAction>(Job.getSource());
  if (!IsLink && (StringRef(Job.getCreator().getName()) != "clang" ||
                  isa<PreprocessJobAction>(Job.getSource()) ||
                  Job.getInputInfos().empty() || writesToStdout(Job)))
    return;
  using Ticks = std::chrono::duration<long long, std::ratio<1, 10000000>>;
  const double Seconds = std::chrono::duration<double>(End - Start).count();
  OS << " time(" << Job.getExecutable() << ")=";
  if (!Plus) {
    OS << llvm::format("%.3f", Seconds) << 's' << getCLEndOfLine(OS);
    return;
  }
  auto GetTicks = [](std::chrono::steady_clock::time_point T) {
    return static_cast<long long>(
        std::chrono::duration_cast<Ticks>(T.time_since_epoch()).count());
  };
  OS << llvm::format("%.5f", Seconds) << "s < " << GetTicks(Start) << " - "
     << GetTicks(End) << " >";
  if (!IsLink && First)
    OS << " BB";
  SmallString<256> File;
  if (IsLink) {
    if (!Job.getOutputFilenames().empty())
      File = Job.getOutputFilenames().front();
  } else if (Job.getInputInfos()[0].isFilename()) {
    File = Job.getInputInfos()[0].getFilename();
  }
  if (!File.empty()) {
    (void)Job.getCreator().getToolChain().getVFS().makeAbsolute(File);
    llvm::sys::path::native(File);
    llvm::sys::path::remove_dots(File, /*remove_dot_dot=*/true);
  }
  OS << " [" << File << ']' << getCLEndOfLine(OS);
}

void Compilation::ExecuteJobs(const JobList &Jobs,
                              FailingCommandList &FailingCommands,
                              bool LogOnly) const {
  // According to UNIX standard, driver need to continue compiling all the
  // inputs on the command line even one of them failed.
  // In all but CLMode, execute all the jobs unless the necessary inputs for the
  // job is missing due to previous failures.
  bool CanRunJobsInParallel =
      !LogOnly && !getDriver().CCPrintOptions &&
      !getDriver().CCPrintProcessStats && !getDriver().CCGenDiagnostics &&
      !getDriver().IsCLMode() && !getArgs().hasArg(options::OPT_v) &&
      Redirects.empty() && !PostCallback;

  // CL-DX-ECHO: cl 19.44 prints the file name (no directory) of each source it
  // compiles before that source's diagnostics, also with /nologo: on stdout,
  // on stderr for /E, /EP and /P (also here if stdout carries an output).
  // clang-cl's own /showFilenames already prints the names (on stderr).
  //
  // cl 19.51 compiles in batches: up to 20 consecutive sources of one language.
  // With more than one source on the command line it prints "Generating
  // Code..." after each batch (not with /GL) and "Compiling..." before the next
  // one, on stdout; neither with /MP, nor if no object is made (/Zs,
  // /exportHeader without /Fo).
  bool CLEcho = getDriver().IsCLMode() && !LogOnly &&
                !getArgs().hasFlag(options::OPT__SLASH_showFilenames,
                                   options::OPT__SLASH_showFilenames_, false);
  // CL-BD: after the source name, on the stream the name goes to (stdout;
  // stderr when the pass writes its output to stdout or preprocesses).
  const bool CLPasses = getDriver().IsCLMode() && !LogOnly &&
                        getArgs().hasArg(options::OPT__SLASH_Bd);
  // CL-TIME-REPORTS: /Bt and /Bt+, the last one counts.
  const Arg *CLTime = getDriver().IsCLMode() && !LogOnly
                          ? getArgs().getLastArg(options::OPT__SLASH_Bt,
                                                 options::OPT__SLASH_Bt_plus)
                          : nullptr;
  bool CLTimeFirst = true;
  const auto &JobStorage = Jobs.getJobs();
  constexpr unsigned CLMaxBatch = 20;
  const bool CLGenerates = !getArgs().hasFlag(options::OPT__SLASH_GL,
                                              options::OPT__SLASH_GL_, false);
  bool CLBatches = false;
  if (CLEcho && !getArgs().hasArg(options::OPT__SLASH_MP) &&
      !getArgs().hasArg(options::OPT_fsyntax_only) &&
      (!getArgs().hasArg(options::OPT__SLASH_exportHeader) ||
       getArgs().hasArg(options::OPT__SLASH_Fo)))
    CLBatches = llvm::count_if(JobStorage, [](const auto &Job) {
                  return isCLCompile(*Job) && !isCLAnalysisPass(*Job) &&
                         !isa<PreprocessJobAction>(Job->getSource()) &&
                         !writesToStdout(*Job);
                }) > 1;
  unsigned CLBatch = 0;
  bool CLBatchIsCXX = false;
  auto CLEndBatch = [&]() {
    if (CLBatches && CLBatch && CLGenerates) {
      llvm::outs() << "Generating Code..." << getCLEndOfLine(llvm::outs());
      llvm::outs().flush();
    }
    CLBatch = 0;
  };
  // CL-COMPILER-PDB: cl opens the program database of /Zi and /ZI before it
  // compiles a source, so the file is there also after a failed compile, and a
  // link in the same command that writes a PDB of the same name comes later.
  SmallString<128> CLPDB, CLIDB;
  if (getDriver().IsCLMode() && !LogOnly && !getDriver().CCGenDiagnostics) {
    CLPDB = getCLCompilerPDBName(getArgs());
    if (!CLPDB.empty()) {
      (void)getDriver().getVFS().makeAbsolute(CLPDB);
      llvm::sys::path::native(CLPDB);
    }
    CLIDB = getCLCompilerIDBName(getArgs());
    if (!CLIDB.empty()) {
      (void)getDriver().getVFS().makeAbsolute(CLIDB);
      llvm::sys::path::native(CLIDB);
    }
  }
  for (size_t I = 0; I < JobStorage.size();) {
    const auto &Job = *JobStorage[I];
    if (ActionFailed(&Job.getSource(), FailingCommands)) {
      ++I;
      continue;
    }
    // B13: the second compile of /dynamicdeopt (Clang.cpp) has the source
    // action of the job before it; cl names the source once.
    const bool SecondJobOfAction =
        I != 0 && &JobStorage[I - 1]->getSource() == &Job.getSource();
    if (CLEcho && !SecondJobOfAction) {
      const Action &Src = Job.getSource();
      if (isCLCompile(Job)) {
        StringRef Name =
            llvm::sys::path::filename(Job.getInputInfos()[0].getFilename());
        if (isa<PreprocessJobAction>(Src) || writesToStdout(Job)) {
          llvm::errs() << Name << "\n";
        } else {
          const bool IsCXX = types::isCXX(Job.getInputInfos()[0].getType());
          if (CLBatches && CLBatch &&
              (CLBatch == CLMaxBatch || IsCXX != CLBatchIsCXX)) {
            CLEndBatch();
            llvm::outs() << "Compiling..." << getCLEndOfLine(llvm::outs());
          }
          CLBatchIsCXX = IsCXX;
          ++CLBatch;
          llvm::outs() << Name << getCLEndOfLine(llvm::outs());
        }
        llvm::outs().flush();
      } else if (isa<LinkJobAction, StaticLibJobAction>(Src)) {
        CLEndBatch();
      }
    }
    if (CLPasses) {
      if (isa<PreprocessJobAction>(Job.getSource()) || writesToStdout(Job)) {
        printCLPass(Job, llvm::errs());
      } else {
        printCLPass(Job, llvm::outs());
        llvm::outs().flush();
      }
    }

    if (!CLPDB.empty() && usesCLCompilerPDB(Job) &&
        !updateCLCompilerPDB(CLPDB)) {
      getDriver().Diag(diag::err_drv_cl_open_pdb)
          << llvm::sys::path::filename(Job.getInputInfos()[0].getBaseInput())
          << CLPDB;
      FailingCommands.push_back(std::make_pair(1, &Job));
      ++I;
      continue;
    }
    // B13: /ZI's .idb (CompilerPDB.h); cl reports no error of its own for it.
    if (!CLIDB.empty() && usesCLCompilerPDB(Job))
      (void)updateCLCompilerPDB(CLIDB);

    if (CanRunJobsInParallel) {
      if (std::optional<ParallelOffloadJobGroupResult> Result =
              tryExecuteParallelOffloadJobGroup(getDriver(), getArgs(),
                                                Redirects, JobStorage, I,
                                                FailingCommands)) {
        I += Result->NumJobs;
        continue;
      }
    }

    const Command *FailingCommand = nullptr;
    const auto CLTimeStart = std::chrono::steady_clock::now();
    const int Res = ExecuteCommand(Job, FailingCommand, LogOnly);
    if (CLTime) {
      printCLTime(Job,
                  CLTime->getOption().matches(options::OPT__SLASH_Bt_plus),
                  CLTimeFirst, CLTimeStart, std::chrono::steady_clock::now(),
                  llvm::outs());
      llvm::outs().flush();
      CLTimeFirst = false;
    }
    if (Res) {
      FailingCommands.push_back(std::make_pair(Res, FailingCommand));
      // CL-MULTI-SOURCE-CONTINUE: cl 19.44 (observed) compiles every source
      // after one fails, then links nothing; jobs that need a failed job's
      // output are skipped by InputsOk above. Upstream bailed here in cl mode.
    }
    ++I;
  }
  CLEndBatch();
}

void Compilation::initCompilationForDiagnostics() {
  ForDiagnostics = true;

  // Free actions and jobs.
  Actions.clear();
  AllActions.clear();
  Jobs.clear();

  // Remove temporary files.
  if (!TheDriver.isSaveTempsEnabled() && !ForceKeepTempFiles)
    CleanupFileList(TempFiles);

  // Clear temporary/results file lists.
  TempFiles.clear();
  ResultFiles.clear();
  FailureResultFiles.clear();

  // Remove any user specified output.  Claim any unclaimed arguments, so as
  // to avoid emitting warnings about unused args.
  OptSpecifier OutputOpts[] = {
      options::OPT_o,  options::OPT_MD, options::OPT_MMD, options::OPT_M,
      options::OPT_MM, options::OPT_MF, options::OPT_MG,  options::OPT_MJ,
      options::OPT_MQ, options::OPT_MT, options::OPT_MV};
  for (const auto &Opt : OutputOpts) {
    if (TranslatedArgs->hasArg(Opt))
      TranslatedArgs->eraseArg(Opt);
  }
  TranslatedArgs->ClaimAllArgs();

  // Force re-creation of the toolchain Args, otherwise our modifications just
  // above will have no effect.
  for (auto Arg : TCArgs)
    if (Arg.second != TranslatedArgs)
      delete Arg.second;
  TCArgs.clear();

  // Redirect stdout/stderr to /dev/null.
  Redirects = {std::nullopt, {""}, {""}};

  // Temporary files added by diagnostics should be kept.
  ForceKeepTempFiles = true;
}

StringRef Compilation::getSysRoot() const {
  return getDriver().SysRoot;
}

void Compilation::Redirect(ArrayRef<std::optional<StringRef>> Redirects) {
  this->Redirects = Redirects;
}
