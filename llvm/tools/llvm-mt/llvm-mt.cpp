//===- llvm-mt.cpp - Merge .manifest files ---------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===---------------------------------------------------------------------===//
//
// Merge .manifest files.  This is intended to be a platform-independent port
// of Microsoft's mt.exe.
//
//===---------------------------------------------------------------------===//

#include "llvm/Config/llvm-config.h" // for LLVM_ON_UNIX
#include "llvm/Option/Arg.h"
#include "llvm/Option/ArgList.h"
#include "llvm/Option/Option.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/ConvertUTF.h"
#include "llvm/Support/Error.h"
#include "llvm/Support/FileOutputBuffer.h"
#include "llvm/Support/LLVMDriver.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/PrettyStackTrace.h"
#include "llvm/Support/Process.h"
#include "llvm/Support/Signals.h"
#include "llvm/Support/WithColor.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/WindowsManifest/WindowsManifestMerger.h"

#include <optional>
#include <system_error>

#ifdef _WIN32
#include "llvm/Support/WindowsError.h"
#include "llvm/Support/Windows/WindowsSupport.h"
#endif

using namespace llvm;

namespace {

enum ID {
  OPT_INVALID = 0, // This is not an option ID.
#define OPTION(...) LLVM_MAKE_OPT_ID(__VA_ARGS__),
#include "Opts.inc"
#undef OPTION
};

#define OPTTABLE_STR_TABLE_CODE
#include "Opts.inc"
#undef OPTTABLE_STR_TABLE_CODE

#define OPTTABLE_PREFIXES_TABLE_CODE
#include "Opts.inc"
#undef OPTTABLE_PREFIXES_TABLE_CODE

using namespace llvm::opt;
static constexpr opt::OptTable::Info InfoTable[] = {
#define OPTION(...) LLVM_CONSTRUCT_OPT_INFO(__VA_ARGS__),
#include "Opts.inc"
#undef OPTION
};

class CvtResOptTable : public opt::GenericOptTable {
public:
  CvtResOptTable()
      : opt::GenericOptTable(OptionStrTable, OptionPrefixesTable, InfoTable,
                             true) {}
};
} // namespace

[[noreturn]] static void reportError(Twine Msg) {
  WithColor::error(errs(), "llvm-mt") << Msg << '\n';
  exit(1);
}

static void reportError(StringRef Input, std::error_code EC) {
  reportError(Twine(Input) + ": " + EC.message());
}

static void error(Error EC) {
  if (EC)
    handleAllErrors(std::move(EC), [&](const ErrorInfoBase &EI) {
      reportError(EI.message());
    });
}

namespace {
/// The operand of /inputresource, /outputresource and /updateresource:
/// file[;[#]id]. The default is 1, the manifest of a program.
struct ManifestResource {
  std::string File;
  unsigned ID = 1;
};
} // namespace

static ManifestResource parseResource(StringRef Value) {
  ManifestResource R;
  auto [File, ID] = Value.rsplit(';');
  if (Value.contains(';')) {
    ID.consume_front("#");
    if (ID.getAsInteger(10, R.ID) || R.ID > 0xffff)
      reportError("invalid resource ID in '" + Value + "'");
  }
  if (File.empty())
    reportError("no file name in '" + Value + "'");
  R.File = File.str();
  return R;
}

/// Read a manifest of an executable image; null if it does not have it.
static std::unique_ptr<MemoryBuffer> readResource(const ManifestResource &R) {
#ifdef _WIN32
  SmallVector<wchar_t, 128> Path;
  if (std::error_code EC = sys::windows::widenPath(R.File, Path))
    reportError(R.File, EC);
  HMODULE Module = ::LoadLibraryExW(
      Path.data(), nullptr,
      LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
  if (!Module)
    reportError(R.File, mapLastWindowsError());
  std::unique_ptr<MemoryBuffer> Buffer;
  if (HRSRC Info = ::FindResourceW(Module, MAKEINTRESOURCEW(R.ID),
                                   MAKEINTRESOURCEW(/*RT_MANIFEST*/ 24)))
    if (HGLOBAL Data = ::LoadResource(Module, Info))
      Buffer = MemoryBuffer::getMemBufferCopy(
          StringRef(static_cast<const char *>(::LockResource(Data)),
                    ::SizeofResource(Module, Info)),
          R.File);
  ::FreeLibrary(Module);
  return Buffer;
#else
  reportError("the resources of '" + R.File +
              "' can only be read on a Windows host");
#endif
}

/// Write \p Manifest into an executable image.
static void writeResource(const ManifestResource &R, MemoryBufferRef Manifest) {
#ifdef _WIN32
  SmallVector<wchar_t, 128> Path;
  if (std::error_code EC = sys::windows::widenPath(R.File, Path))
    reportError(R.File, EC);
  HANDLE Update =
      ::BeginUpdateResourceW(Path.data(), /*bDeleteExistingResources=*/FALSE);
  if (!Update)
    reportError(R.File, mapLastWindowsError());
  if (!::UpdateResourceW(Update, MAKEINTRESOURCEW(/*RT_MANIFEST*/ 24),
                         MAKEINTRESOURCEW(R.ID),
                         MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US),
                         const_cast<char *>(Manifest.getBufferStart()),
                         Manifest.getBufferSize())) {
    std::error_code EC = mapLastWindowsError();
    ::EndUpdateResourceW(Update, /*fDiscard=*/TRUE);
    reportError(R.File, EC);
  }
  if (!::EndUpdateResourceW(Update, /*fDiscard=*/FALSE))
    reportError(R.File, mapLastWindowsError());
#else
  reportError("the resources of '" + R.File +
              "' can only be written on a Windows host");
#endif
}

int llvm_mt_main(int Argc, char **Argv, const llvm::ToolContext &) {
  CvtResOptTable T;
  unsigned MAI, MAC;
  SmallVector<const char *, 32> ArgsArr(Argv + 1, Argv + Argc);
  BumpPtrAllocator Alloc;
  StringSaver Saver(Alloc);
  cl::ExpandResponseFiles(Saver, cl::TokenizeWindowsCommandLine, ArgsArr);
  opt::InputArgList InputArgs = T.ParseArgs(ArgsArr, MAI, MAC);

  // /manifest takes every file name up to the next option.
  std::vector<std::string> InputFiles;
  SmallPtrSet<const opt::Arg *, 8> ManifestInputs;
  bool InManifestList = false;
  for (const opt::Arg *Arg : InputArgs) {
    if (Arg->getOption().matches(OPT_manifest)) {
      InManifestList = true;
      InputFiles.push_back(Arg->getValue());
    } else if (InManifestList && Arg->getOption().matches(OPT_INPUT) &&
               !StringRef(Arg->getValue()).starts_with("/") &&
               !StringRef(Arg->getValue()).starts_with("-")) {
      InputFiles.push_back(Arg->getValue());
      ManifestInputs.insert(Arg);
    } else {
      InManifestList = false;
    }
  }

  for (auto *Arg : InputArgs.filtered(OPT_INPUT)) {
    if (ManifestInputs.contains(Arg))
      continue;
    auto ArgString = Arg->getAsString(InputArgs);
    std::string Diag;
    raw_string_ostream OS(Diag);
    OS << "invalid option '" << ArgString << "'";

    std::string Nearest;
    if (T.findNearest(ArgString, Nearest) < 2)
      OS << ", did you mean '" << Nearest << "'?";

    reportError(OS.str());
  }

  for (auto &Arg : InputArgs) {
    if (Arg->getOption().matches(OPT_unsupported)) {
      outs() << "llvm-mt: ignoring unsupported '" << Arg->getOption().getName()
             << "' option\n";
    }
  }

  if (InputArgs.hasArg(OPT_help)) {
    T.printHelp(outs(), "llvm-mt [options] file...", "Manifest Tool", false);
    return 0;
  }

  std::optional<ManifestResource> InputResource, OutputResource;
  if (const opt::Arg *A =
          InputArgs.getLastArg(OPT_input_resource, OPT_update_resource))
    InputResource = parseResource(A->getValue());
  if (const opt::Arg *A =
          InputArgs.getLastArg(OPT_output_resource, OPT_update_resource))
    OutputResource = parseResource(A->getValue());

  if (InputFiles.size() == 0 && !InputResource) {
    reportError("no input file specified");
  }

  StringRef OutputFile;
  if (InputArgs.hasArg(OPT_out)) {
    OutputFile = InputArgs.getLastArgValue(OPT_out);
  } else if (OutputResource) {
    // The manifest only goes into the image.
  } else if (InputFiles.size() == 1 && !InputResource) {
    OutputFile = InputFiles[0];
  } else {
    reportError("no output file specified");
  }

  windows_manifest::WindowsManifestMerger Merger;

  // The manifest of the image comes first, as in mt.exe.
  std::unique_ptr<MemoryBuffer> ImageManifest;
  if (InputResource) {
    ImageManifest = readResource(*InputResource);
    if (!ImageManifest)
      reportError("'" + InputResource->File + "' has no manifest with the ID " +
                  Twine(InputResource->ID));
    error(Merger.merge(*ImageManifest));
  }

  for (const auto &File : InputFiles) {
    ErrorOr<std::unique_ptr<MemoryBuffer>> ManifestOrErr =
        MemoryBuffer::getFile(File);
    if (!ManifestOrErr)
      reportError(File, ManifestOrErr.getError());
    error(Merger.merge(*ManifestOrErr.get()));
  }

  std::unique_ptr<MemoryBuffer> OutputBuffer = Merger.getMergedManifest();
  if (!OutputBuffer)
    reportError("empty manifest not written");

  int ExitCode = 0;
  if (InputArgs.hasArg(OPT_notify_update)) {
    // Assume if we couldn't open the output file then it doesn't exist meaning
    // there was a change.
    bool Same = true;
    if (!OutputFile.empty()) {
      ErrorOr<std::unique_ptr<MemoryBuffer>> OutBuffOrErr =
          MemoryBuffer::getFile(OutputFile);
      Same = OutBuffOrErr &&
             (*OutBuffOrErr)->getBuffer() == OutputBuffer->getBuffer();
    }
    if (OutputResource) {
      std::unique_ptr<MemoryBuffer> Old = readResource(*OutputResource);
      Same &= Old && Old->getBuffer() == OutputBuffer->getBuffer();
    }
    if (!Same) {
#if LLVM_ON_UNIX
      ExitCode = 0xbb;
#elif defined(_WIN32)
      ExitCode = 0x41020001;
#endif
    }
  }

  if (OutputResource)
    writeResource(*OutputResource, *OutputBuffer);
  if (OutputFile.empty())
    return ExitCode;

  Expected<std::unique_ptr<FileOutputBuffer>> FileOrErr =
      FileOutputBuffer::create(OutputFile, OutputBuffer->getBufferSize());
  if (!FileOrErr)
    reportError(OutputFile, errorToErrorCode(FileOrErr.takeError()));
  std::unique_ptr<FileOutputBuffer> FileBuffer = std::move(*FileOrErr);
  std::copy(OutputBuffer->getBufferStart(), OutputBuffer->getBufferEnd(),
            FileBuffer->getBufferStart());
  error(FileBuffer->commit());
  return ExitCode;
}
