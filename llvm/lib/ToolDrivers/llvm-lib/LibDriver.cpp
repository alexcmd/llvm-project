//===- LibDriver.cpp - lib.exe-compatible driver --------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// Defines an interface to a lib.exe-compatible driver that also understands
// bitcode files. Used by llvm-lib and lld-link /lib.
//
//===----------------------------------------------------------------------===//

#include "llvm/ToolDrivers/llvm-lib/LibDriver.h"
#include "LibImplib.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/StringSet.h"
#include "llvm/BinaryFormat/COFF.h"
#include "llvm/BinaryFormat/Magic.h"
#include "llvm/Bitcode/BitcodeReader.h"
#include "llvm/Config/llvm-config.h"
#include "llvm/Object/ArchiveWriter.h"
#include "llvm/Object/COFF.h"
#include "llvm/Object/COFFExportFile.h"
#include "llvm/Object/COFFModuleDefinition.h"
#include "llvm/Object/WindowsMachineFlag.h"
#include "llvm/Option/Arg.h"
#include "llvm/Option/ArgList.h"
#include "llvm/Option/OptTable.h"
#include "llvm/Option/Option.h"
#include "llvm/Support/CRLFOStream.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/Process.h"
#include "llvm/Support/StringSaver.h"
#include "llvm/Support/VCSRevision.h"
#include "llvm/Support/VirtualFileSystem.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/WindowsDriver/MSVCPaths.h"
#include <ctime>
#include <optional>

using namespace llvm;
using namespace llvm::object;

namespace {

#define OPTTABLE_STR_TABLE_CODE
#include "Options.inc"
#undef OPTTABLE_STR_TABLE_CODE

enum {
  OPT_INVALID = 0,
#define OPTION(...) LLVM_MAKE_OPT_ID(__VA_ARGS__),
#include "Options.inc"
#undef OPTION
};

#define OPTTABLE_PREFIXES_TABLE_CODE
#include "Options.inc"
#undef OPTTABLE_PREFIXES_TABLE_CODE

using namespace llvm::opt;
static constexpr opt::OptTable::Info InfoTable[] = {
#define OPTION(...) LLVM_CONSTRUCT_OPT_INFO(__VA_ARGS__),
#include "Options.inc"
#undef OPTION
};

class LibOptTable : public opt::GenericOptTable {
public:
  LibOptTable()
      : opt::GenericOptTable(OptionStrTable, OptionPrefixesTable, InfoTable,
                             true) {}
};
} // namespace

static std::string getDefaultOutputPath(const NewArchiveMember &FirstMember) {
  SmallString<128> Val = StringRef(FirstMember.Buf->getBufferIdentifier());
  sys::path::replace_extension(Val, ".lib");
  return std::string(Val);
}

static std::vector<StringRef> getSearchPaths(opt::InputArgList *Args,
                                             StringSaver &Saver) {
  std::vector<StringRef> Ret;
  // Add current directory as first item of the search path.
  Ret.push_back("");

  // Add /libpath flags.
  for (auto *Arg : Args->filtered(OPT_libpath))
    Ret.push_back(Arg->getValue());

  // Add $LIB.
  std::optional<std::string> EnvOpt = sys::Process::GetEnv("LIB");
  if (!EnvOpt)
    return Ret;
  StringRef Env = Saver.save(*EnvOpt);
  while (!Env.empty()) {
    StringRef Path;
    std::tie(Path, Env) = Env.split(';');
    Ret.push_back(Path);
  }
  return Ret;
}

// Opens a file. Path has to be resolved already. (used for def file)
std::unique_ptr<MemoryBuffer> openFile(const Twine &Path) {
  ErrorOr<std::unique_ptr<llvm::MemoryBuffer>> MB =
      MemoryBuffer::getFile(Path, /*IsText=*/true);

  if (std::error_code EC = MB.getError()) {
    llvm::errs() << "cannot open file " << Path << ": " << EC.message() << "\n";
    return nullptr;
  }

  return std::move(*MB);
}

static std::string findInputFile(StringRef File, ArrayRef<StringRef> Paths) {
  for (StringRef Dir : Paths) {
    SmallString<128> Path = Dir;
    sys::path::append(Path, File);
    if (sys::fs::exists(Path))
      return std::string(Path);
  }
  return "";
}

static void fatalOpenError(llvm::Error E, Twine File) {
  if (!E)
    return;
  handleAllErrors(std::move(E), [&](const llvm::ErrorInfoBase &EIB) {
    llvm::errs() << "error opening '" << File << "': " << EIB.message() << '\n';
    exit(1);
  });
}

static void doList(opt::InputArgList &Args, raw_ostream &Out) {
  // lib.exe prints the contents of the first archive file.
  std::unique_ptr<MemoryBuffer> B;
  for (auto *Arg : Args.filtered(OPT_INPUT)) {
    // Create or open the archive object.
    ErrorOr<std::unique_ptr<MemoryBuffer>> MaybeBuf = MemoryBuffer::getFile(
        Arg->getValue(), /*IsText=*/false, /*RequiresNullTerminator=*/false);
    fatalOpenError(errorCodeToError(MaybeBuf.getError()), Arg->getValue());

    if (identify_magic(MaybeBuf.get()->getBuffer()) == file_magic::archive) {
      B = std::move(MaybeBuf.get());
      break;
    }
  }

  // lib.exe doesn't print an error if no .lib files are passed.
  if (!B)
    return;

  Error Err = Error::success();
  object::Archive Archive(B->getMemBufferRef(), Err);
  fatalOpenError(std::move(Err), B->getBufferIdentifier());

  std::vector<StringRef> Names;
  for (auto &C : Archive.children(Err)) {
    Expected<StringRef> NameOrErr = C.getName();
    fatalOpenError(NameOrErr.takeError(), B->getBufferIdentifier());
    Names.push_back(NameOrErr.get());
  }
  for (auto Name : reverse(Names))
    Out << Name << '\n';
  fatalOpenError(std::move(Err), B->getBufferIdentifier());
}

static Expected<COFF::MachineTypes> getCOFFFileMachine(MemoryBufferRef MB) {
  std::error_code EC;
  auto Obj = object::COFFObjectFile::create(MB);
  if (!Obj)
    return Obj.takeError();

  uint16_t Machine = (*Obj)->getMachine();
  if (Machine != COFF::IMAGE_FILE_MACHINE_I386 &&
      Machine != COFF::IMAGE_FILE_MACHINE_AMD64 &&
      Machine != COFF::IMAGE_FILE_MACHINE_R4000 &&
      Machine != COFF::IMAGE_FILE_MACHINE_ARMNT && !COFF::isAnyArm64(Machine)) {
    return createStringError(inconvertibleErrorCode(),
                             "unknown machine: " + std::to_string(Machine));
  }

  return static_cast<COFF::MachineTypes>(Machine);
}

static Expected<COFF::MachineTypes> getBitcodeFileMachine(MemoryBufferRef MB) {
  Expected<std::string> TripleStr = getBitcodeTargetTriple(MB);
  if (!TripleStr)
    return TripleStr.takeError();

  Triple T(*TripleStr);
  switch (T.getArch()) {
  case Triple::x86:
    return COFF::IMAGE_FILE_MACHINE_I386;
  case Triple::x86_64:
    return COFF::IMAGE_FILE_MACHINE_AMD64;
  case Triple::arm:
    return COFF::IMAGE_FILE_MACHINE_ARMNT;
  case Triple::aarch64:
    return T.isWindowsArm64EC() ? COFF::IMAGE_FILE_MACHINE_ARM64EC
                                : COFF::IMAGE_FILE_MACHINE_ARM64;
  case Triple::mipsel:
    return COFF::IMAGE_FILE_MACHINE_R4000;
  default:
    return createStringError(inconvertibleErrorCode(),
                             "unknown arch in target triple: " + *TripleStr);
  }
}

static bool machineMatches(COFF::MachineTypes LibMachine,
                           COFF::MachineTypes FileMachine) {
  if (LibMachine == FileMachine)
    return true;
  // ARM64EC mode allows both pure ARM64, ARM64EC and X64 objects to be mixed in
  // the archive.
  switch (LibMachine) {
  case COFF::IMAGE_FILE_MACHINE_ARM64:
    return FileMachine == COFF::IMAGE_FILE_MACHINE_ARM64X;
  case COFF::IMAGE_FILE_MACHINE_ARM64EC:
  case COFF::IMAGE_FILE_MACHINE_ARM64X:
    return COFF::isAnyArm64(FileMachine) ||
           FileMachine == COFF::IMAGE_FILE_MACHINE_AMD64;
  default:
    return false;
  }
}

static void appendFile(std::vector<NewArchiveMember> &Members,
                       COFF::MachineTypes &LibMachine,
                       std::string &LibMachineSource, MemoryBufferRef MB) {
  file_magic Magic = identify_magic(MB.getBuffer());

  if (Magic != file_magic::coff_object && Magic != file_magic::bitcode &&
      Magic != file_magic::archive && Magic != file_magic::windows_resource &&
      Magic != file_magic::coff_import_library) {
    llvm::errs() << MB.getBufferIdentifier()
                 << ": not a COFF object, bitcode, archive, import library or "
                    "resource file\n";
    exit(1);
  }

  // If a user attempts to add an archive to another archive, llvm-lib doesn't
  // handle the first archive file as a single file. Instead, it extracts all
  // members from the archive and add them to the second archive. This behavior
  // is for compatibility with Microsoft's lib command.
  if (Magic == file_magic::archive) {
    Error Err = Error::success();
    object::Archive Archive(MB, Err);
    fatalOpenError(std::move(Err), MB.getBufferIdentifier());

    for (auto &C : Archive.children(Err)) {
      Expected<MemoryBufferRef> ChildMB = C.getMemoryBufferRef();
      if (!ChildMB) {
        handleAllErrors(ChildMB.takeError(), [&](const ErrorInfoBase &EIB) {
          llvm::errs() << MB.getBufferIdentifier() << ": " << EIB.message()
                       << "\n";
        });
        exit(1);
      }

      appendFile(Members, LibMachine, LibMachineSource, *ChildMB);
    }

    fatalOpenError(std::move(Err), MB.getBufferIdentifier());
    return;
  }

  // Check that all input files have the same machine type.
  // Mixing normal objects and LTO bitcode files is fine as long as they
  // have the same machine type.
  // Doing this here duplicates the header parsing work that writeArchive()
  // below does, but it's not a lot of work and it's a bit awkward to do
  // in writeArchive() which needs to support many tools, can't assume the
  // input is COFF, and doesn't have a good way to report errors.
  if (Magic == file_magic::coff_object || Magic == file_magic::bitcode) {
    Expected<COFF::MachineTypes> MaybeFileMachine =
        (Magic == file_magic::coff_object) ? getCOFFFileMachine(MB)
                                           : getBitcodeFileMachine(MB);
    if (!MaybeFileMachine) {
      handleAllErrors(MaybeFileMachine.takeError(),
                      [&](const ErrorInfoBase &EIB) {
                        llvm::errs() << MB.getBufferIdentifier() << ": "
                                     << EIB.message() << "\n";
                      });
      exit(1);
    }
    COFF::MachineTypes FileMachine = *MaybeFileMachine;

    // FIXME: Once lld-link rejects multiple resource .obj files:
    // Call convertResToCOFF() on .res files and add the resulting
    // COFF file to the .lib output instead of adding the .res file, and remove
    // this check. See PR42180.
    if (FileMachine != COFF::IMAGE_FILE_MACHINE_UNKNOWN) {
      if (LibMachine == COFF::IMAGE_FILE_MACHINE_UNKNOWN) {
        if (FileMachine == COFF::IMAGE_FILE_MACHINE_ARM64EC) {
            llvm::errs() << MB.getBufferIdentifier() << ": file machine type "
                         << machineToStr(FileMachine)
                         << " conflicts with inferred library machine type,"
                         << " use /machine:arm64ec or /machine:arm64x\n";
            exit(1);
        }
        LibMachine = FileMachine;
        LibMachineSource =
            (" (inferred from earlier file '" + MB.getBufferIdentifier() + "')")
                .str();
      } else if (!machineMatches(LibMachine, FileMachine)) {
        llvm::errs() << MB.getBufferIdentifier() << ": file machine type "
                     << machineToStr(FileMachine)
                     << " conflicts with library machine type "
                     << machineToStr(LibMachine) << LibMachineSource << '\n';
        exit(1);
      }
    }
  }

  Members.emplace_back(MB);
}

// link.exe /LIB reads a '/' argument that is not an existing file as an
// option: LNK4044, ignored (probed with link and lib 14.51.36231).
static bool isUnknownSlashOption(StringRef Arg) {
  if (!Arg.starts_with("/") || sys::fs::exists(Arg))
    return false;
  llvm::errs() << "LINK : warning LNK4044: unrecognized option '" << Arg
               << "'; ignored\n";
  return true;
}

// The time stamp of what /DEF writes (the import library's members and archive
// headers, the .exp). lib.exe 14.51 (measured, x64, x86, ARM64EC, ARM64X; with
// and without objects) writes the current time; under /Brepro or
// /experimental:deterministic a content hash, date -1 and FFFFFFFF, which an
// empty Stamp stands for. SOURCE_DATE_EPOCH replaces the current time as in
// lld-link. Returns false after an error message.
static bool getDefTimeStamp(const opt::InputArgList &Args,
                            std::optional<uint32_t> &Stamp) {
  Stamp.reset();
  if (Args.hasArg(OPT_repro))
    return true;
  for (auto *Arg : Args.filtered(OPT_experimental))
    if (StringRef(Arg->getValue()).equals_insensitive("deterministic"))
      return true;
  uint32_t Time;
  if (std::optional<std::string> Epoch =
          sys::Process::GetEnv("SOURCE_DATE_EPOCH")) {
    if (StringRef(*Epoch).getAsInteger(0, Time)) {
      llvm::errs() << "invalid SOURCE_DATE_EPOCH timestamp: " << *Epoch
                   << ".  Expected 32-bit integer\n";
      return false;
    }
  } else {
    Time = static_cast<uint32_t>(time(nullptr));
  }
  Stamp = Time;
  return true;
}

// LIB-DEF-FROMOBJ: link /LIB /DEF[:file] [/NAME:dll] [/EXPORT:x] objs...
// writes <out>.lib (import library) and <out>.exp (exports object). Exports:
// the .def EXPORTS, the objects' /EXPORT directives and /EXPORT options. DLL
// name: .def LIBRARY, else /NAME, else <out stem>.dll. Output: /OUT, else the
// first object's stem. Machine: /MACHINE, else the objects, else x64 with
// LNK4068 (as link.exe).
static int linkStyleImportLibrary(opt::InputArgList &Args,
                                  COFF::MachineTypes LibMachine,
                                  std::string OutputPath, StringRef Argv0,
                                  std::optional<uint32_t> TimeStamp,
                                  raw_ostream &Out) {
  std::vector<COFFShortExport> Exports;
  std::string DllName;
  std::string DefPath, Directives;
  if (auto *A = Args.getLastArg(OPT_deffile)) {
    DefPath = A->getValue();
    std::unique_ptr<MemoryBuffer> MB = openFile(A->getValue());
    if (!MB)
      return 1;
    COFF::MachineTypes DefMachine = LibMachine == COFF::IMAGE_FILE_MACHINE_UNKNOWN
                                        ? COFF::IMAGE_FILE_MACHINE_AMD64
                                        : LibMachine;
    if (MB->getBufferSize()) {
      Expected<COFFModuleDefinition> Def =
          parseCOFFModuleDefinition(*MB, DefMachine, /*MingwDef=*/false);
      if (!Def) {
        llvm::errs() << "error parsing definition\n"
                     << toString(Def.takeError()) << "\n";
        return 1;
      }
      Exports = std::move(Def->Exports);
      DllName = Def->OutputFile;
      Directives = getCOFFExpDirectives(*Def);
    }
  }

  BumpPtrAllocator Alloc;
  StringSaver Saver(Alloc);
  std::vector<StringRef> SearchPaths = getSearchPaths(&Args, Saver);
  std::vector<std::unique_ptr<MemoryBuffer>> MBs;
  std::vector<COFFShortExport> DirectiveExports;
  StringSet<> Defined;
  bool AllCoff = true, AnyObject = false;
  std::string FirstInput;
  for (auto *Arg : Args.filtered(OPT_INPUT)) {
    std::string Path = findInputFile(Arg->getValue(), SearchPaths);
    if (Path.empty()) {
      if (isUnknownSlashOption(Arg->getValue()))
        continue;
      llvm::errs() << Arg->getValue() << ": no such file or directory\n";
      return 1;
    }
    ErrorOr<std::unique_ptr<MemoryBuffer>> MOrErr = MemoryBuffer::getFile(
        Path, /*IsText=*/false, /*RequiresNullTerminator=*/false);
    fatalOpenError(errorCodeToError(MOrErr.getError()), Path);
    MemoryBufferRef MBRef = (*MOrErr)->getMemBufferRef();
    if (FirstInput.empty())
      FirstInput = Path;
    if (identify_magic(MBRef.getBuffer()) == file_magic::coff_object) {
      if (LibMachine == COFF::IMAGE_FILE_MACHINE_UNKNOWN) {
        if (Expected<COFF::MachineTypes> M = getCOFFFileMachine(MBRef))
          LibMachine = *M;
        else
          consumeError(M.takeError());
      }
      if (Error E =
              libimplib::collectDirectiveExports(MBRef, DirectiveExports)) {
        llvm::errs() << Path << ": " << toString(std::move(E)) << "\n";
        return 1;
      }
    }
    AnyObject = true;
    AllCoff &= libimplib::collectDefinedSymbols(MBRef, Defined);
    MBs.push_back(std::move(*MOrErr));
  }
  // lib.exe 14.51 (probed, F224): the exports in the order .def, /EXPORT,
  // directives; it numbers the import library's members in that order.
  std::vector<libimplib::ExportOrigin> Origins(Exports.size(),
                                               libimplib::ExportOrigin::Def);
  for (auto *A : Args.filtered(OPT_export)) {
    COFFShortExport E;
    if (Error Err = libimplib::parseExportSpec(A->getValue(), E)) {
      llvm::errs() << toString(std::move(Err)) << "\n";
      return 1;
    }
    Exports.push_back(std::move(E));
    Origins.push_back(libimplib::ExportOrigin::Option);
  }
  for (COFFShortExport &E : DirectiveExports) {
    Exports.push_back(std::move(E));
    Origins.push_back(libimplib::ExportOrigin::Directive);
  }
  if (LibMachine == COFF::IMAGE_FILE_MACHINE_UNKNOWN) {
    llvm::errs() << "LINK : warning LNK4068: /MACHINE not specified; "
                    "defaulting to X64\n";
    LibMachine = COFF::IMAGE_FILE_MACHINE_AMD64;
  }
  for (size_t I = 0; I != Exports.size(); ++I)
    if (Origins[I] != libimplib::ExportOrigin::Def)
      libimplib::decorateLinkExport(Exports[I], LibMachine);

  if (OutputPath.empty()) {
    SmallString<128> P(FirstInput.empty()
                           ? (DllName.empty() ? std::string("a.lib") : DllName)
                           : FirstInput);
    if (!FirstInput.empty() || !DllName.empty())
      sys::path::replace_extension(P, ".lib");
    OutputPath = std::string(P);
  }
  if (DllName.empty()) {
    if (auto *A = Args.getLastArg(OPT_name)) {
      DllName = A->getValue();
    } else if (!DefPath.empty()) {
      // lib.exe 14.51 (probed, F224): the .def's stem without LIBRARY.
      SmallString<128> P(sys::path::filename(DefPath));
      sys::path::replace_extension(P, ".dll");
      DllName = std::string(P);
    } else {
      SmallString<128> P(sys::path::filename(OutputPath));
      sys::path::replace_extension(P, ".dll");
      DllName = std::string(P);
    }
  }

  // F224: an export no object defines stops the run, nothing is written
  // (lib.exe 14.51, probed; as lld-link). Not checked without objects, with
  // inputs that are not COFF objects, or on ARM64EC.
  if (AnyObject && AllCoff && !COFF::isArm64EC(LibMachine)) {
    unsigned N = libimplib::reportUnresolvedExports(Exports, Origins, Defined,
                                                    LibMachine, DefPath);
    if (N) {
      llvm::errs() << OutputPath << " : fatal error LNK1120: " << N
                   << " unresolved externals\n";
      return 1120;
    }
  }

  // F224: the import library as link.exe writes it (order met, hints,
  // imports by ordinal, link layout); the .exp as lld-link writes it.
  std::vector<COFFShortExport> Imports = Exports;
  libimplib::prepareLinkImports(Imports, LibMachine, /*DefOnly=*/false,
                                LibMachine == COFF::IMAGE_FILE_MACHINE_ARM64EC);
  SmallString<128> ExpPath(OutputPath);
  sys::path::replace_extension(ExpPath, ".exp");
  Out << "   Creating library " << OutputPath << " and object " << ExpPath
      << "\n";
  COFFImportLibraryStyle Style = getOpenRTImportLibraryStyle();
  Style.TimeStamp = TimeStamp;
  if (Error E = writeImportLibrary(DllName, OutputPath, Imports, LibMachine,
                                   /*MinGW=*/false, {}, &Style)) {
    llvm::errs() << OutputPath << ": " << toString(std::move(E)) << "\n";
    return 1;
  }
  const uint32_t Stamp = TimeStamp.value_or(0xFFFFFFFF);
  if (Error E = libimplib::writeLinkExportFile(ExpPath, DllName, Exports, {},
                                               LibMachine, /*DefOnly=*/false,
                                               DefPath, Directives, Argv0,
                                               Stamp)) {
    llvm::errs() << ExpPath << ": " << toString(std::move(E)) << "\n";
    return 1;
  }
  return 0;
}

int llvm::libDriverMain(ArrayRef<const char *> ArgsArr) {
  BumpPtrAllocator Alloc;
  StringSaver Saver(Alloc);

  // Parse command line arguments.
  SmallVector<const char *, 20> NewArgs(ArgsArr);
  cl::ExpandResponseFiles(Saver, cl::TokenizeWindowsCommandLine, NewArgs);
  ArgsArr = NewArgs;

  // F234: lib.exe ends every line on stdout with CRLF (measured: 14.51, pipe
  // and file). Messages go to errs(), whose lines the CRT ends with CRLF.
  CRLFOStream Out(outs());

  LibOptTable Table;
  unsigned MissingIndex;
  unsigned MissingCount;
  opt::InputArgList Args =
      Table.ParseArgs(ArgsArr.slice(1), MissingIndex, MissingCount);

  // LOGO-OPENRT: lib.exe (14.51, also as link /lib) prints its logo on stdout,
  // two lines and an empty one, first in every run without /nologo (no input,
  // /?, /list, errors too); it reads no LINK/_LINK_ for it. Ours is worded as
  // our own (llvm::getOpenRTLogo).
  if (!Args.hasArg(OPT_nologo)) {
    SmallString<128> BinDir(sys::fs::getMainExecutable(ArgsArr[0], nullptr));
    sys::path::remove_filename(BinDir);
#ifdef LLVM_REVISION
    StringRef Revision = LLVM_REVISION;
#else
    StringRef Revision;
#endif
    std::string Logo = getOpenRTLogo(*vfs::getRealFileSystem(), BinDir,
                                     "llvm-lib", LLVM_VERSION_STRING, Revision);
    Out << Logo << "\n\n";
  }

  if (MissingCount) {
    llvm::errs() << "missing arg value for \""
                 << Args.getArgString(MissingIndex) << "\", expected "
                 << MissingCount
                 << (MissingCount == 1 ? " argument.\n" : " arguments.\n");
    return 1;
  }
  for (auto *Arg : Args.filtered(OPT_UNKNOWN))
    llvm::errs() << "ignoring unknown argument: " << Arg->getAsString(Args)
                 << "\n";

  // Handle /help
  if (Args.hasArg(OPT_help)) {
    // LOGO-OPENRT: the logo is the header of /?, as in lib.exe; no
    // "OVERVIEW:" line, the option list stays.
    std::string Help;
    raw_string_ostream OS(Help);
    Table.printHelp(OS, "llvm-lib [options] file...", "LLVM Lib");
    StringRef Text(Help);
    if (Text.consume_front("OVERVIEW: "))
      Text = Text.split("\n\n").second;
    Out << Text;
    return 0;
  }

  // Parse /ignore:
  llvm::StringSet<> IgnoredWarnings;
  for (auto *Arg : Args.filtered(OPT_ignore))
    IgnoredWarnings.insert(Arg->getValue());

  // get output library path, if any
  std::string OutputPath;
  if (auto *Arg = Args.getLastArg(OPT_out)) {
    OutputPath = Arg->getValue();
  }

  COFF::MachineTypes LibMachine = COFF::IMAGE_FILE_MACHINE_UNKNOWN;
  std::string LibMachineSource;
  if (auto *Arg = Args.getLastArg(OPT_machine)) {
    LibMachine = getMachineType(Arg->getValue());
    if (LibMachine == COFF::IMAGE_FILE_MACHINE_UNKNOWN) {
      llvm::errs() << "unknown /machine: arg " << Arg->getValue() << '\n';
      return 1;
    }
    LibMachineSource =
        std::string(" (from '/machine:") + Arg->getValue() + "' flag)";
  }

  std::optional<uint32_t> TimeStamp;
  if (Args.hasArg(OPT_deffile, OPT_deffile_bare) &&
      !getDefTimeStamp(Args, TimeStamp))
    return 1;

  // LIB-DEF-FROMOBJ: link.exe semantics for bare /DEF, or /DEF:file together
  // with objects or /EXPORT. A /DEF:file alone keeps the llvm-lib path below.
  if (Args.hasArg(OPT_deffile_bare) ||
      (Args.hasArg(OPT_deffile) &&
       (Args.hasArgNoClaim(OPT_INPUT) || Args.hasArg(OPT_export))))
    return linkStyleImportLibrary(Args, LibMachine, OutputPath, ArgsArr[0],
                                  TimeStamp, Out);

  // create an import library
  if (Args.hasArg(OPT_deffile)) {

    if (OutputPath.empty()) {
      llvm::errs() << "no output path given\n";
      return 1;
    }

    if (LibMachine == COFF::IMAGE_FILE_MACHINE_UNKNOWN) {
      llvm::errs() << "/def option requires /machine to be specified" << '\n';
      return 1;
    }

    std::unique_ptr<MemoryBuffer> MB =
        openFile(Args.getLastArg(OPT_deffile)->getValue());
    if (!MB)
      return 1;

    if (!MB->getBufferSize()) {
      llvm::errs() << "definition file empty\n";
      return 1;
    }

    // F224: names as written; prepareLinkImports decorates them as lib.exe.
    Expected<COFFModuleDefinition> Def = parseCOFFModuleDefinition(
        *MB, LibMachine, /*MingwDef=*/false, /*AddUnderscores=*/false);

    if (!Def) {
      llvm::errs() << "error parsing definition\n"
                   << errorToErrorCode(Def.takeError()).message();
      return 1;
    }

    std::vector<COFFShortExport> NativeExports;
    std::string OutputFile = Def->OutputFile;
    if (OutputFile.empty()) {
      // lib.exe 14.51 (probed, F224): the .def's stem without LIBRARY.
      SmallString<128> P(
          sys::path::filename(Args.getLastArg(OPT_deffile)->getValue()));
      sys::path::replace_extension(P, ".dll");
      OutputFile = std::string(P);
    }
    std::string Directives = getCOFFExpDirectives(*Def);

    if (isArm64EC(LibMachine) && Args.hasArg(OPT_nativedeffile)) {
      std::unique_ptr<MemoryBuffer> NativeMB =
          openFile(Args.getLastArg(OPT_nativedeffile)->getValue());
      if (!NativeMB)
        return 1;

      if (!NativeMB->getBufferSize()) {
        llvm::errs() << "native definition file empty\n";
        return 1;
      }

      Expected<COFFModuleDefinition> NativeDef =
          parseCOFFModuleDefinition(*NativeMB, COFF::IMAGE_FILE_MACHINE_ARM64);

      if (!NativeDef) {
        llvm::errs() << "error parsing native definition\n"
                     << errorToErrorCode(NativeDef.takeError()).message();
        return 1;
      }
      NativeExports = std::move(NativeDef->Exports);
      OutputFile = std::move(NativeDef->OutputFile);
    }

    // F224: lib.exe 14.51 /DEF (probed) writes the import library as
    // link.exe does (lld-link's writer and rules: "name @n" is imported by
    // ordinal, hints are name-table indexes) and the .exp beside it, after
    // "Creating library"; ARM64EC: the pair X.exp and X.a64n.exp.
    std::vector<COFFShortExport> Imports = Def->Exports;
    libimplib::prepareLinkImports(Imports, LibMachine, /*DefOnly=*/true,
                                  LibMachine ==
                                          COFF::IMAGE_FILE_MACHINE_ARM64EC &&
                                      NativeExports.empty());
    if (!NativeExports.empty())
      libimplib::prepareLinkImports(NativeExports,
                                    COFF::IMAGE_FILE_MACHINE_ARM64,
                                    /*DefOnly=*/true, /*ZeroHints=*/false);
    SmallString<128> ExpPath(OutputPath);
    sys::path::replace_extension(ExpPath, ".exp");
    Out << "   Creating library " << OutputPath << " and object " << ExpPath
        << "\n";
    COFFImportLibraryStyle Style = getOpenRTImportLibraryStyle();
    Style.TimeStamp = TimeStamp;
    if (Error E =
            writeImportLibrary(OutputFile, OutputPath, Imports, LibMachine,
                               /*MinGW=*/false, NativeExports, &Style)) {
      handleAllErrors(std::move(E), [&](const ErrorInfoBase &EI) {
        llvm::errs() << OutputPath << ": " << EI.message() << "\n";
      });
      return 1;
    }
    {
      if (Error E = libimplib::writeLinkExportFile(
              ExpPath, OutputFile, Def->Exports, NativeExports, LibMachine,
              /*DefOnly=*/true, Args.getLastArg(OPT_deffile)->getValue(),
              Directives, ArgsArr[0], TimeStamp.value_or(0xFFFFFFFF))) {
        llvm::errs() << ExpPath << ": " << toString(std::move(E)) << "\n";
        return 1;
      }
    }
    return 0;
  }

  // If no input files and not told otherwise, silently do nothing to match
  // lib.exe
  if (!Args.hasArgNoClaim(OPT_INPUT) && !Args.hasArg(OPT_llvmlibempty)) {
    if (!IgnoredWarnings.contains("emptyoutput")) {
      llvm::errs() << "warning: no input files, not writing output file\n";
      llvm::errs() << "         pass /llvmlibempty to write empty .lib file,\n";
      llvm::errs() << "         pass /ignore:emptyoutput to suppress warning\n";
      if (Args.hasFlag(OPT_WX, OPT_WX_no, false)) {
        llvm::errs() << "treating warning as error due to /WX\n";
        return 1;
      }
    }
    return 0;
  }

  if (Args.hasArg(OPT_lst)) {
    doList(Args, Out);
    return 0;
  }

  std::vector<StringRef> SearchPaths = getSearchPaths(&Args, Saver);

  std::vector<std::unique_ptr<MemoryBuffer>> MBs;
  StringSet<> Seen;
  std::vector<NewArchiveMember> Members;

  // Create a NewArchiveMember for each input file.
  for (auto *Arg : Args.filtered(OPT_INPUT)) {
    // Find a file
    std::string Path = findInputFile(Arg->getValue(), SearchPaths);
    if (Path.empty()) {
      if (isUnknownSlashOption(Arg->getValue()))
        continue;
      llvm::errs() << Arg->getValue() << ": no such file or directory\n";
      return 1;
    }

    // Input files are uniquified by pathname. If you specify the exact same
    // path more than once, all but the first one are ignored.
    //
    // Note that there's a loophole in the rule; you can prepend `.\` or
    // something like that to a path to make it look different, and they are
    // handled as if they were different files. This behavior is compatible with
    // Microsoft lib.exe.
    if (!Seen.insert(Path).second)
      continue;

    // Open a file.
    ErrorOr<std::unique_ptr<MemoryBuffer>> MOrErr = MemoryBuffer::getFile(
        Path, /*IsText=*/false, /*RequiresNullTerminator=*/false);
    fatalOpenError(errorCodeToError(MOrErr.getError()), Path);
    MemoryBufferRef MBRef = (*MOrErr)->getMemBufferRef();

    // Append a file.
    appendFile(Members, LibMachine, LibMachineSource, MBRef);

    // Take the ownership of the file buffer to keep the file open.
    MBs.push_back(std::move(*MOrErr));
  }

  // Create an archive file.
  if (OutputPath.empty()) {
    if (!Members.empty()) {
      OutputPath = getDefaultOutputPath(Members[0]);
    } else {
      llvm::errs() << "no output path given, and cannot infer with no inputs\n";
      return 1;
    }
  }

  bool Thin = Args.hasArg(OPT_llvmlibthin);
  if (Thin) {
    for (NewArchiveMember &Member : Members) {
      if (sys::path::is_relative(Member.MemberName)) {
        Expected<std::string> PathOrErr =
            computeArchiveRelativePath(OutputPath, Member.MemberName);
        if (PathOrErr)
          Member.MemberName = Saver.save(*PathOrErr);
      }
    }
  }

  // For compatibility with MSVC, reverse member vector after de-duplication.
  std::reverse(Members.begin(), Members.end());

  auto Symtab = Args.hasFlag(OPT_llvmlibindex, OPT_llvmlibindex_no,
                             /*default=*/true)
                    ? SymtabWritingMode::NormalSymtab
                    : SymtabWritingMode::NoSymtab;

  if (Error E = writeArchive(
          OutputPath, Members, Symtab,
          Thin ? object::Archive::K_GNU : object::Archive::K_COFF,
          /*Deterministic=*/true, Thin, nullptr, COFF::isArm64EC(LibMachine))) {
    handleAllErrors(std::move(E), [&](const ErrorInfoBase &EI) {
      llvm::errs() << OutputPath << ": " << EI.message() << "\n";
    });
    return 1;
  }

  return 0;
}
