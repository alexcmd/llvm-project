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
#include "llvm/Object/ArchiveWriter.h"
#include "llvm/Object/COFF.h"
#include "llvm/Object/COFFModuleDefinition.h"
#include "llvm/Object/WindowsMachineFlag.h"
#include "llvm/Option/Arg.h"
#include "llvm/Option/ArgList.h"
#include "llvm/Option/OptTable.h"
#include "llvm/Option/Option.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/Process.h"
#include "llvm/Support/StringSaver.h"
#include "llvm/Support/raw_ostream.h"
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

static void doList(opt::InputArgList &Args) {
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
    llvm::outs() << Name << '\n';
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

// openrt I-51 G6: lib.exe /DEF:file (observed on 14.51 x86 and x64). The
// import member of an EXPORTS entry is named after its external name (the
// left side of `ext=internal`; the internal name or forwarder target plays no
// part). On x86 the symbol is that name with a leading underscore unless it
// starts with '?' or '@', and the name type is NOPREFIX for underscored
// symbols, NAME otherwise: `sfun@8` -> _sfun@8 NOPREFIX, `_f@4` -> __f@4
// NOPREFIX, `w=w@16` -> _w NOPREFIX, `@f@8` and `?f@@YAXH@Z` NAME. An entry
// with an ordinal is imported by ordinal, NONAME or not (x64 too). Entries
// with `== importname` or EXPORTAS keep the llvm-lib meaning.
static void applyLibDefImportNames(std::vector<COFFShortExport> &Exports,
                                   COFF::MachineTypes Machine) {
  if (Machine != COFF::IMAGE_FILE_MACHINE_I386 &&
      Machine != COFF::IMAGE_FILE_MACHINE_AMD64)
    return;
  for (COFFShortExport &E : Exports) {
    if (!E.ImportName.empty() || !E.ExportAs.empty())
      continue;
    std::string Ext = E.ExtName.empty() ? E.Name : E.ExtName;
    E.ExtName.clear();
    E.SymbolName.clear();
    if (E.Ordinal != 0)
      E.Noname = true;
    if (Machine == COFF::IMAGE_FILE_MACHINE_I386 &&
        !StringRef(Ext).starts_with("?") && !StringRef(Ext).starts_with("@")) {
      E.Name = "_" + Ext;
      // writeImportLibrary types `_x@n` as NAME; the import name selects
      // NOPREFIX (`_x` without '@' already gets it).
      if (StringRef(Ext).contains('@'))
        E.ImportName = Ext;
    } else {
      E.Name = Ext;
    }
  }
}

// The tool's own path, for the .exp's S_ENVBLOCK.
static std::string LibToolPath;

static std::string absoluteNativePath(StringRef P) {
  SmallString<128> A(P);
  sys::fs::make_absolute(A);
  sys::path::native(A);
  return std::string(A);
}

// Hints and member order as lib.exe / link.exe 14.51 (observed): an import
// by name gets the index of its entry name in the DLL's sorted name table
// (PRIVATE counted, NONAME not); an export with an explicit ordinal is
// imported by ordinal; members are sorted by symbol. ExpExports are the
// finalized exports (sorted by entry name, ordinals assigned), LibExports the
// import library entries in the same order.
static void applyLibExeHints(ArrayRef<COFFShortExport> ExpExports,
                             const std::vector<bool> &ExplicitOrdinal,
                             std::vector<COFFShortExport> &LibExports) {
  std::vector<std::string> NameTable;
  for (const COFFShortExport &E : ExpExports)
    if (!E.Noname)
      NameTable.push_back(E.ExtName.empty() ? E.Name : E.ExtName);
  for (size_t I = 0; I != LibExports.size(); ++I) {
    COFFShortExport &L = LibExports[I];
    const COFFShortExport &X = ExpExports[I];
    L.Ordinal = X.Ordinal;
    if (ExplicitOrdinal[I])
      L.Noname = true;
    if (L.Noname)
      continue;
    StringRef Entry = X.ExtName.empty() ? X.Name : X.ExtName;
    L.Ordinal = llvm::lower_bound(NameTable, Entry) - NameTable.begin();
  }
  llvm::stable_sort(LibExports,
                    [](const COFFShortExport &A, const COFFShortExport &B) {
                      return A.Name < B.Name;
                    });
}

// LIB-DEF-FROMOBJ: link /LIB /DEF[:file] [/NAME:dll] [/EXPORT:x] objs...
// writes <out>.lib (import library) and <out>.exp (exports object). Exports:
// the .def EXPORTS, the objects' /EXPORT directives and /EXPORT options. DLL
// name: .def LIBRARY, else /NAME, else <out stem>.dll. Output: /OUT, else the
// first object's stem. Machine: /MACHINE, else the objects, else x64 with
// LNK4068 (as link.exe).
//
// x86 names (link.exe 14.51, observed). /EXPORT directives and options name
// the symbol as is; the exported name drops a leading '_' unless the name
// has an '@' ("_f" exports "f", "_g@8" exports "_g@8"). A .def entry "n"
// names the symbol "_n", except: names starting with '?' or '@'; and, when
// objects are given, names with an '@' and names an object defines, which
// are taken as is. The import member of a .def entry gets the same '_' as
// its symbol ("a=c" imports "_a", "a=d@8" imports "a").
static int linkStyleImportLibrary(opt::InputArgList &Args,
                                  COFF::MachineTypes LibMachine,
                                  std::string OutputPath) {
  std::vector<COFFShortExport> DefExports, DirExports;
  std::string DllName, DefPath;
  std::optional<bool> DefIsDll;
  if (auto *A = Args.getLastArg(OPT_deffile)) {
    std::unique_ptr<MemoryBuffer> MB = openFile(A->getValue());
    if (!MB)
      return 1;
    DefPath = absoluteNativePath(A->getValue());
    COFF::MachineTypes DefMachine = LibMachine == COFF::IMAGE_FILE_MACHINE_UNKNOWN
                                        ? COFF::IMAGE_FILE_MACHINE_AMD64
                                        : LibMachine;
    if (MB->getBufferSize()) {
      Expected<COFFModuleDefinition> Def =
          parseCOFFModuleDefinition(*MB, DefMachine, /*MingwDef=*/false,
                                    /*AddUnderscores=*/false);
      if (!Def) {
        llvm::errs() << "error parsing definition\n"
                     << toString(Def.takeError()) << "\n";
        return 1;
      }
      DefExports = std::move(Def->Exports);
      DllName = Def->OutputFile;
      DefIsDll = Def->IsDll;
    }
  }

  BumpPtrAllocator Alloc;
  StringSaver Saver(Alloc);
  std::vector<StringRef> SearchPaths = getSearchPaths(&Args, Saver);
  std::vector<std::unique_ptr<MemoryBuffer>> MBs;
  std::string FirstInput;
  StringSet<> Defined;
  bool HaveObjects = false;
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
      HaveObjects = true;
      if (LibMachine == COFF::IMAGE_FILE_MACHINE_UNKNOWN) {
        if (Expected<COFF::MachineTypes> M = getCOFFFileMachine(MBRef))
          LibMachine = *M;
        else
          consumeError(M.takeError());
      }
      if (Error E = libimplib::collectDirectiveExports(MBRef, DirExports)) {
        llvm::errs() << Path << ": " << toString(std::move(E)) << "\n";
        return 1;
      }
      if (Error E = libimplib::collectDefinedSymbols(MBRef, Defined)) {
        llvm::errs() << Path << ": " << toString(std::move(E)) << "\n";
        return 1;
      }
    }
    MBs.push_back(std::move(*MOrErr));
  }
  std::vector<bool> FromOption(DirExports.size(), false);
  for (auto *A : Args.filtered(OPT_export)) {
    COFFShortExport E;
    if (Error Err = libimplib::parseExportSpec(A->getValue(), E)) {
      llvm::errs() << toString(std::move(Err)) << "\n";
      return 1;
    }
    DirExports.push_back(std::move(E));
    FromOption.push_back(true);
  }
  if (LibMachine == COFF::IMAGE_FILE_MACHINE_UNKNOWN) {
    llvm::errs() << "LINK : warning LNK4068: /MACHINE not specified; "
                    "defaulting to X64\n";
    LibMachine = COFF::IMAGE_FILE_MACHINE_AMD64;
  }
  const bool X86 = LibMachine == COFF::IMAGE_FILE_MACHINE_I386;

  // One list in exports-object form: Name the internal name, ExtName the
  // exported name when it differs, SymbolName the symbol, ImportName the
  // import member's symbol. MemberPrefixed: that symbol got a '_' added (an
  // x86 "_x@n" member is then imported without the prefix).
  std::vector<COFFShortExport> Exports;
  StringMap<bool> MemberPrefixed;
  // Per entry name: where the name came from (for the message; empty: an
  // object's own directive, not checked) and the name to look up.
  StringMap<std::pair<std::string, std::string>> MustResolve;
  std::string DefArg;
  if (auto *A = Args.getLastArg(OPT_deffile))
    DefArg = A->getValue();
  auto IsDecorated = [](StringRef N) {
    return N.starts_with("?") || N.starts_with("@");
  };
  for (COFFShortExport &D : DefExports) {
    COFFShortExport E = D;
    std::string Entry = D.ExtName.empty() ? D.Name : D.ExtName;
    bool Forwarder = !D.ExtName.empty() && StringRef(D.Name).contains('.');
    bool Prefixed = false;
    if (X86 && !Forwarder && !IsDecorated(D.Name)) {
      StringRef N = D.Name;
      Prefixed = !(HaveObjects && (N.contains('@') || Defined.contains(N)));
    } else if (X86 && Forwarder) {
      Prefixed = true;
    }
    if (!Forwarder)
      E.SymbolName = Prefixed ? "_" + D.Name : D.Name;
    E.ImportName =
        Prefixed && !IsDecorated(Entry) ? "_" + Entry : Entry;
    MemberPrefixed.try_emplace(Entry, Prefixed && !IsDecorated(Entry));
    // A forwarder "x=dll.func" is checked as "func" (link.exe, observed).
    StringRef Checked = D.Name;
    if (Forwarder)
      Checked = Checked.substr(Checked.rfind('.') + 1);
    MustResolve.try_emplace(Entry, DefArg, Checked.str());
    Exports.push_back(std::move(E));
  }
  for (COFFShortExport &D : DirExports) {
    COFFShortExport E = D;
    StringRef Sym = D.Name;
    if (D.ExtName.empty() && X86 && Sym.starts_with("_") && !Sym.contains('@'))
      E.ExtName = Sym.drop_front().str();
    E.SymbolName = D.Name;
    E.ImportName = D.ExtName.empty() ? D.Name : D.ExtName;
    StringRef Entry = E.ExtName.empty() ? E.Name : E.ExtName;
    MemberPrefixed.try_emplace(Entry, false);
    if (FromOption[&D - DirExports.data()])
      MustResolve.try_emplace(Entry, "LINK", D.Name);
    else
      MustResolve.try_emplace(Entry, "", "");
    Exports.push_back(std::move(E));
  }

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
    } else {
      SmallString<128> P(sys::path::filename(OutputPath));
      sys::path::replace_extension(P, ".dll");
      DllName = std::string(P);
    }
  }

  libimplib::ExpObjectOptions Opts;
  libimplib::finalizeExports(Exports, &Opts.ExplicitOrdinal);

  // link.exe 14.51 (observed): with objects, a .def entry or /EXPORT option
  // whose name has no '@' and does not start with '?' must be defined by an
  // object, as "n" or (x86) "_n"; else LNK2001 per name, in entry name order,
  // then LNK1120 and no output. The objects' own directives are not checked.
  if (HaveObjects) {
    unsigned Unresolved = 0;
    for (const COFFShortExport &X : Exports) {
      StringRef Entry = X.ExtName.empty() ? X.Name : X.ExtName;
      auto It = MustResolve.find(Entry);
      if (It == MustResolve.end() || It->second.first.empty())
        continue;
      StringRef N = It->second.second;
      if (N.empty() || N.contains('@') || N.starts_with("?"))
        continue;
      if (Defined.contains(N) || (X86 && Defined.contains(("_" + N).str())))
        continue;
      llvm::errs() << It->second.first
                   << " : error LNK2001: unresolved external symbol " << N
                   << "\n";
      ++Unresolved;
    }
    if (Unresolved) {
      llvm::errs() << OutputPath << " : fatal error LNK1120: " << Unresolved
                   << " unresolved externals\n";
      return 1120;
    }
  }

  std::vector<COFFShortExport> LibExports;
  for (const COFFShortExport &X : Exports) {
    COFFShortExport L = X;
    L.Name = X.ImportName;
    L.ExtName.clear();
    L.SymbolName.clear();
    L.ImportName.clear();
    StringRef Entry = X.ExtName.empty() ? X.Name : X.ExtName;
    // writeImportLibrary types "_x@n" as NAME; the import name selects
    // NOPREFIX for a member that got its '_' here.
    if (X86 && MemberPrefixed.lookup(Entry) && StringRef(L.Name).contains('@'))
      L.ImportName = StringRef(L.Name).drop_front().str();
    LibExports.push_back(std::move(L));
  }
  applyLibExeHints(Exports, Opts.ExplicitOrdinal, LibExports);

  SmallString<128> ExpPath(OutputPath);
  sys::path::replace_extension(ExpPath, ".exp");
  llvm::outs() << "   Creating library " << OutputPath << " and object "
                 << ExpPath << "\n";
  if (Error E = writeImportLibrary(DllName, OutputPath, LibExports, LibMachine,
                                   /*MinGW=*/false)) {
    llvm::errs() << OutputPath << ": " << toString(std::move(E)) << "\n";
    return 1;
  }
  // As lib /DEF: " /DLL /OUT:<name>" for LIBRARY, " /OUT:<name>" for NAME.
  if (DefIsDll)
    Opts.Directives = (*DefIsDll ? " /DLL /OUT:" : " /OUT:") + DllName;
  Opts.DefPath = DefPath;
  Opts.ToolPath = LibToolPath;
  if (Error E = libimplib::writeExportsObject(ExpPath, DllName, Exports,
                                              LibMachine, Opts)) {
    llvm::errs() << ExpPath << ": " << toString(std::move(E)) << "\n";
    return 1;
  }
  return 0;
}

int llvm::libDriverMain(ArrayRef<const char *> ArgsArr) {
  BumpPtrAllocator Alloc;
  StringSaver Saver(Alloc);

  LibToolPath = absoluteNativePath(
      sys::fs::getMainExecutable(ArgsArr.empty() ? "" : ArgsArr[0],
                                 reinterpret_cast<void *>(&LibToolPath)));

  // Parse command line arguments.
  SmallVector<const char *, 20> NewArgs(ArgsArr);
  cl::ExpandResponseFiles(Saver, cl::TokenizeWindowsCommandLine, NewArgs);
  ArgsArr = NewArgs;

  LibOptTable Table;
  unsigned MissingIndex;
  unsigned MissingCount;
  opt::InputArgList Args =
      Table.ParseArgs(ArgsArr.slice(1), MissingIndex, MissingCount);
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
    Table.printHelp(outs(), "llvm-lib [options] file...", "LLVM Lib");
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

  // LIB-DEF-FROMOBJ: link.exe semantics for bare /DEF, or /DEF:file together
  // with objects or /EXPORT. A /DEF:file alone keeps the llvm-lib path below.
  if (Args.hasArg(OPT_deffile_bare) ||
      (Args.hasArg(OPT_deffile) &&
       (Args.hasArgNoClaim(OPT_INPUT) || Args.hasArg(OPT_export))))
    return linkStyleImportLibrary(Args, LibMachine, OutputPath);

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

    Expected<COFFModuleDefinition> Def =
        parseCOFFModuleDefinition(*MB, LibMachine, /*MingwDef=*/false,
                                  /*AddUnderscores=*/false);

    if (!Def) {
      llvm::errs() << "error parsing definition\n"
                   << errorToErrorCode(Def.takeError()).message();
      return 1;
    }

    // openrt I-51: lib.exe 14.51 /DEF (x86 and x64, observed) also writes
    // <out>.exp, the exports object to link the DLL with; orders the import
    // members by symbol name; and gives each import by name the index of its
    // entry name in the DLL's sorted name table (PRIVATE ones counted, NONAME
    // ones not) as hint. Defs with LLVM's EXPORTAS or "==" keep the old
    // output.
    const bool LibExeDef =
        (LibMachine == COFF::IMAGE_FILE_MACHINE_I386 ||
         LibMachine == COFF::IMAGE_FILE_MACHINE_AMD64) &&
        llvm::none_of(Def->Exports, [](const COFFShortExport &E) {
          return !E.ExportAs.empty() || !E.ImportName.empty();
        });
    std::vector<COFFShortExport> ExpExports;
    libimplib::ExpObjectOptions ExpOpts;
    std::vector<std::string> EntryNames;
    std::vector<std::string> NameTable;
    if (LibExeDef) {
      ExpExports = Def->Exports;
      libimplib::finalizeExports(ExpExports, &ExpOpts.ExplicitOrdinal);
      for (const COFFShortExport &E : Def->Exports)
        EntryNames.push_back(E.ExtName.empty() ? E.Name : E.ExtName);
      for (const COFFShortExport &E : ExpExports)
        if (!E.Noname)
          NameTable.push_back(E.ExtName.empty() ? E.Name : E.ExtName);
      // finalizeExports sorted them by entry name already.
    }

    applyLibDefImportNames(Def->Exports, LibMachine);

    if (LibExeDef) {
      for (size_t I = 0; I != Def->Exports.size(); ++I) {
        COFFShortExport &E = Def->Exports[I];
        if (E.Noname || E.Ordinal)
          continue;
        auto It = llvm::lower_bound(NameTable, EntryNames[I]);
        if (It != NameTable.end() && *It == EntryNames[I])
          E.Ordinal = It - NameTable.begin();
      }
      llvm::stable_sort(Def->Exports, [](const COFFShortExport &A,
                                         const COFFShortExport &B) {
        return A.Name < B.Name;
      });
    }

    std::vector<COFFShortExport> NativeExports;
    std::string OutputFile = Def->OutputFile;
    // lib.exe: without LIBRARY or NAME the DLL is named after the output.
    if (LibExeDef && OutputFile.empty())
      OutputFile = (sys::path::stem(OutputPath) + ".dll").str();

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

    SmallString<128> ExpPath(OutputPath);
    sys::path::replace_extension(ExpPath, ".exp");
    if (LibExeDef)
      llvm::outs() << "   Creating library " << OutputPath << " and object "
                   << ExpPath << "\n";
    if (Error E =
            writeImportLibrary(OutputFile, OutputPath, Def->Exports, LibMachine,
                               /*MinGW=*/false, NativeExports)) {
      handleAllErrors(std::move(E), [&](const ErrorInfoBase &EI) {
        llvm::errs() << OutputPath << ": " << EI.message() << "\n";
      });
      return 1;
    }
    if (LibExeDef) {
      // lib.exe: " /DLL /OUT:<name>" for LIBRARY, " /OUT:<name>" for NAME,
      // nothing without either.
      if (Def->IsDll)
        ExpOpts.Directives =
            (*Def->IsDll ? " /DLL /OUT:" : " /OUT:") + OutputFile;
      ExpOpts.DefPath =
          absoluteNativePath(Args.getLastArg(OPT_deffile)->getValue());
      ExpOpts.ToolPath = LibToolPath;
      if (Error E = libimplib::writeExportsObject(ExpPath, OutputFile,
                                                  ExpExports, LibMachine,
                                                  ExpOpts)) {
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
    doList(Args);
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
