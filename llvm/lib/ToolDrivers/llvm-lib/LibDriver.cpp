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
#include "LibDefCheck.h"
#include "LibDiag.h"
#include "LibImplib.h"
#include "LibRepro.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/ADT/StringSet.h"
#include "llvm/BinaryFormat/COFF.h"
#include "llvm/BinaryFormat/Magic.h"
#include "llvm/Bitcode/BitcodeReader.h"
#include "llvm/Config/llvm-config.h"
#include "llvm/Object/ArchiveWriter.h"
#include "llvm/Object/COFF.h"
#include "llvm/Object/COFFExportFile.h"
#include "llvm/Object/COFFInputCheck.h"
#include "llvm/Object/COFFModuleDefinition.h"
#include "llvm/Object/WindowsMachineFlag.h"
#include "llvm/Option/Arg.h"
#include "llvm/Option/ArgList.h"
#include "llvm/Option/OptTable.h"
#include "llvm/Option/Option.h"
#include "llvm/Support/CRLFOStream.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/Errc.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/Process.h"
#include "llvm/Support/StringSaver.h"
#include "llvm/Support/VCSRevision.h"
#include "llvm/Support/VirtualFileSystem.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/WindowsDriver/MSVCPaths.h"
#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <iterator>
#include <optional>
#include <utility>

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

// Opens a .def file.
static std::unique_ptr<MemoryBuffer> openDefFile(StringRef Path,
                                                 LibDiag &Diag) {
  ErrorOr<std::unique_ptr<MemoryBuffer>> MB =
      MemoryBuffer::getFile(Path, /*IsText=*/true);
  if (!MB)
    Diag.fatal(1104, "cannot open file '" + Path + "'");
  return std::move(*MB);
}

// Reads a .def file with lib.exe's messages (LibDefCheck.h). An empty file is
// a module definition without exports.
static COFFModuleDefinition parseDefFile(StringRef Path,
                                         COFF::MachineTypes Machine,
                                         bool AddUnderscores, LibDiag &Diag) {
  std::unique_ptr<MemoryBuffer> MB = openDefFile(Path, Diag);
  std::vector<std::pair<std::string, std::string>> Sections;
  std::string Text = checkLinkDefFile(MB->getBuffer(), Path, Diag, Sections);
  Expected<COFFModuleDefinition> Def = parseCOFFModuleDefinition(
      MemoryBufferRef(Text, Path), Machine, /*MingwDef=*/false,
      AddUnderscores);
  if (!Def)
    Diag.fatal(1118, "syntax error: " + toString(Def.takeError()), Path);
  Def->Sections = std::move(Sections);
  return std::move(*Def);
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

// /LIST and /LIST:file (measured, F247).
static void doList(ArrayRef<StringRef> Inputs, ArrayRef<StringRef> SearchPaths,
                   StringRef ListFile, LibDiag &Diag) {
  // lib.exe prints the contents of the first archive file.
  std::unique_ptr<MemoryBuffer> B;
  for (StringRef Input : Inputs) {
    // Create or open the archive object. lib.exe says nothing about a file it
    // cannot open.
    ErrorOr<std::unique_ptr<MemoryBuffer>> MaybeBuf = MemoryBuffer::getFile(
        findInputFile(Input, SearchPaths), /*IsText=*/false,
        /*RequiresNullTerminator=*/false);
    if (MaybeBuf &&
        identify_magic((*MaybeBuf)->getBuffer()) == file_magic::archive) {
      B = std::move(*MaybeBuf);
      break;
    }
  }

  // lib.exe doesn't print an error if no .lib files are passed.
  if (!B)
    return;

  auto Check = [&](Error E) {
    if (!E)
      return;
    consumeError(std::move(E));
    Diag.fatal(1107,
               "invalid or corrupt file: cannot read at 0x" +
                   utohexstr(B->getBufferSize()),
               sys::path::filename(B->getBufferIdentifier()));
  };
  Error Err = Error::success();
  object::Archive Archive(B->getMemBufferRef(), Err);
  Check(std::move(Err));

  std::vector<StringRef> Names;
  for (auto &C : Archive.children(Err)) {
    Expected<StringRef> NameOrErr = C.getName();
    Check(NameOrErr.takeError());
    Names.push_back(NameOrErr.get());
  }
  if (ListFile.empty()) {
    for (auto Name : reverse(Names))
      Diag.os() << Name << '\n';
  } else {
    std::error_code EC;
    raw_fd_ostream OS(ListFile, EC, sys::fs::OF_None);
    if (EC)
      Diag.fatal(1104, "cannot open file '" + ListFile + "'");
    for (auto Name : reverse(Names))
      OS << Name << "\r\n";
  }
  Check(std::move(Err));
}

static void warnNoMember(StringRef Name, LibDiag &Diag) {
  Diag.warn(4014, "cannot find member object " + Name);
}

// /EXTRACT:member (measured, F247): a copy of the first member of this name in
// the first library, to /OUT or to a file of its name in the current directory.
// The name is that in the archive with its directories, in any case. Objects and
// files that do not exist are not looked at.
static void doExtract(StringRef Name, StringRef OutputPath,
                      ArrayRef<StringRef> Inputs,
                      ArrayRef<StringRef> SearchPaths, LibDiag &Diag) {
  for (StringRef Input : Inputs) {
    // (Read into memory: the output can be the library.)
    ErrorOr<std::unique_ptr<MemoryBuffer>> Buf = MemoryBuffer::getFile(
        findInputFile(Input, SearchPaths), /*IsText=*/false,
        /*RequiresNullTerminator=*/false, /*IsVolatile=*/true);
    if (!Buf)
      continue;
    MemoryBufferRef MB = (*Buf)->getMemBufferRef();
    std::string Shown = sys::path::filename(MB.getBufferIdentifier()).str();
    const file_magic Magic = identify_magic(MB.getBuffer());
    if (Magic == file_magic::unknown)
      if (std::optional<COFFInputError> E = checkCOFFInput(MB.getBuffer()))
        Diag.fatal(E->Code, E->Text, Shown);
    if (Magic != file_magic::archive)
      continue;

    auto Check = [&](Error E) {
      if (!E)
        return;
      consumeError(std::move(E));
      Diag.fatal(1107,
                 "invalid or corrupt file: cannot read at 0x" +
                     utohexstr(MB.getBufferSize()),
                 Shown);
    };
    Error Err = Error::success();
    object::Archive Archive(MB, Err);
    Check(std::move(Err));
    std::optional<StringRef> Contents;
    std::string Path = OutputPath.str();
    for (auto &C : Archive.children(Err)) {
      Expected<StringRef> Member = C.getName();
      Check(Member.takeError());
      if (Contents || !Member->equals_insensitive(Name))
        continue;
      Expected<StringRef> Bytes = C.getBuffer();
      Check(Bytes.takeError());
      Contents = *Bytes;
      if (Path.empty())
        Path = sys::path::filename(*Member, sys::path::Style::windows).str();
    }
    Check(std::move(Err));
    if (!Contents)
      return warnNoMember(Name, Diag);

    std::error_code EC;
    raw_fd_ostream OS(Path, EC, sys::fs::OF_None);
    if (EC)
      Diag.fatal(1104, "cannot open file '" + Path + "'");
    OS << *Contents;
    return;
  }
  Diag.fatal(1131, "no library file specified");
}

// The DLL of /NAME (measured, F247): its file name, .dll without an extension.
static std::string getNameOption(const opt::InputArgList &Args, LibDiag &Diag) {
  const opt::Arg *A = Args.getLastArg(OPT_name);
  if (!A)
    return "";
  StringRef Name = A->getValue();
  StringRef File = sys::path::filename(Name, sys::path::Style::windows);
  if (File != Name)
    Diag.warn(4093, "Drive/Directory component ignored in '/NAME' statement");
  return (File + (sys::path::has_extension(File) ? "" : ".dll")).str();
}

// The options that lib.exe checks in command-line order (measured, F247). Text
// is the option as it was given.
static void checkOption(const opt::Arg &A, StringRef Text, LibDiag &Diag) {
  const opt::Option &O = A.getOption();
  const unsigned ID = O.getID();
  const StringRef Value = A.getNumValues() ? A.getValue() : "";
  auto SyntaxError = [&] {
    Diag.fatal(1117, "syntax error in option '" + Text.drop_front() + "'");
  };
  switch (ID) {
  case OPT_experimental_bare:
  case OPT_export_bare:
  case OPT_extract_bare:
  case OPT_ignore_bare:
  case OPT_include_bare:
  case OPT_machine_bare:
  case OPT_name_bare:
  case OPT_out_bare:
  case OPT_remove_bare:
  case OPT_subsystem_bare:
    Diag.fatal(1146, "no argument specified with option '" + Text + "'");
  case OPT_deffile: // "/DEF:" is "/DEF".
  case OPT_nativedeffile:
  case OPT_linkrepro:
  case OPT_linkreprotarget:
  case OPT_linkreprofullpathrsp:
    return;
  default:
    break;
  }
  if (O.getKind() != opt::Option::JoinedClass)
    return;
  if (Value.empty())
    Diag.fatal(1146, "no argument specified with option '" + Text + "'");
  if (ID == OPT_repro_arg || ID == OPT_nologo_arg) {
    Diag.warn(4056, "extra arguments ignored for option '" + Text + "'");
  } else if (ID == OPT_errorreport) {
    if (!is_contained({"none", "prompt", "queue", "send"}, Value.lower()))
      SyntaxError();
  } else if (ID == OPT_verbose_arg) {
    if (!Value.equals_insensitive("lib"))
      SyntaxError();
  } else if (ID == OPT_experimental) {
    if (!Value.equals_insensitive("deterministic"))
      SyntaxError();
  } else if (ID == OPT_subsystem) {
    // name[,major[.minor]]; the version is not checked further.
    auto [Name, Version] = Value.split(',');
    auto IsNumber = [](StringRef S) {
      return !S.empty() && all_of(S, [](char C) { return isDigit(C); });
    };
    auto [Major, Minor] = Version.split('.');
    if (!is_contained({"boot_application", "console", "efi_application",
                       "efi_boot_service_driver", "efi_rom",
                       "efi_runtime_driver", "native", "posix", "windows"},
                      Name.lower()) ||
        (Value.contains(',') && !IsNumber(Major)) ||
        (Version.contains('.') && !IsNumber(Minor)))
      SyntaxError();
  }
}

// /LINKREPRO:dir, /LINKREPROTARGET:file and /LINKREPROFULLPATHRSP:file. As in
// lib.exe the libraries come before the objects.
static void writeRepro(const opt::InputArgList &Args,
                       ArrayRef<StringRef> Inputs,
                       ArrayRef<StringRef> SearchPaths, LibDiag &Diag,
                       function_ref<void()> PrintLogo) {
  std::vector<LibRepro> Repros;
  const opt::Arg *Out = Args.getLastArg(OPT_out);
  const opt::Arg *Target = Args.getLastArg(OPT_linkreprotarget);
  if (Target && !Out) {
    PrintLogo();
    Diag.fatal(1220, "'/LINKREPROTARGET' requires '/OUT' specification");
  }
  if (const opt::Arg *A = Args.getLastArg(OPT_linkreprofullpathrsp)) {
    // (The logo comes with an error only.)
    SmallString<256> Path(A->getValue());
    if (Path.empty() || sys::fs::is_directory(Path) ||
        (sys::path::has_parent_path(Path) &&
         !sys::fs::is_directory(sys::path::parent_path(Path))))
      PrintLogo();
    Repros.emplace_back(Path, /*FullPaths=*/true, Diag);
  }
  if (const opt::Arg *A = Args.getLastArg(OPT_linkrepro)) {
    StringRef Dir = A->getValue();
    if (!Target || sys::path::filename(Target->getValue())
                       .equals_insensitive(
                           sys::path::filename(Out->getValue()))) {
      PrintLogo();
      if (Dir.empty() || Dir == ".")
        Diag.warn(4046, "LINK_REPRO is set to current directory '" + Dir +
                            "'; ignored");
      else
        Repros.emplace_back(Dir, /*FullPaths=*/false, Diag);
    }
  }
  if (Repros.empty())
    return;

  // The inputs up to the first one that does not exist.
  std::vector<std::string> Libraries, Objects;
  for (StringRef Input : Inputs) {
    std::string Path = findInputFile(Input, SearchPaths);
    file_magic Magic;
    if (Path.empty() || identify_magic(Path, Magic))
      break;
    (Magic == file_magic::archive ? Libraries : Objects)
        .push_back(std::move(Path));
  }

  for (LibRepro &Repro : Repros) {
    for (const opt::Arg *A : Args) {
      const opt::Option &O = A->getOption();
      if (O.matches(OPT_INPUT) || O.matches(OPT_UNKNOWN) ||
          O.matches(OPT_libpath) || O.matches(OPT_libpath_bare) ||
          O.matches(OPT_linkrepro) || O.matches(OPT_linkreprotarget) ||
          O.matches(OPT_linkreprofullpathrsp))
        continue;
      if (O.matches(OPT_out))
        Repro.addOutput("/out:", A->getValue());
      else if (O.matches(OPT_lst_file))
        Repro.addOutput("/list:", A->getValue());
      else if (O.matches(OPT_deffile) && A->getValue()[0] != '\0') {
        if (sys::fs::exists(A->getValue()))
          Repro.addInput("/def:", A->getValue());
      } else {
        Repro.addOption(
            ("/" + StringRef(Args.getArgString(A->getIndex())).drop_front())
                .str());
      }
    }
    for (const std::string &Path : Libraries)
      Repro.addInput("", Path);
    for (const std::string &Path : Objects)
      Repro.addInput("", Path);
    Repro.finish();
  }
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

// A machine type in LNK1112. lib.exe calls the target ARM64X for
// /MACHINE:ARM64EC too.
static StringRef lnkMachineName(COFF::MachineTypes Machine, bool Target) {
  switch (Machine) {
  case COFF::IMAGE_FILE_MACHINE_ARM64:
    return "ARM64";
  case COFF::IMAGE_FILE_MACHINE_ARM64EC:
    return Target ? "ARM64X" : "ARM64EC";
  case COFF::IMAGE_FILE_MACHINE_ARM64X:
    return "ARM64X";
  default:
    return machineToStr(Machine);
  }
}

// Checks the machine type of an input against the library's, which the first
// input gives without /MACHINE.
static void checkMachine(COFF::MachineTypes FileMachine,
                         COFF::MachineTypes &LibMachine, StringRef Shown,
                         LibDiag &Diag) {
  if (FileMachine == COFF::IMAGE_FILE_MACHINE_UNKNOWN)
    return;
  if (FileMachine == COFF::IMAGE_FILE_MACHINE_ARM64EC &&
      (LibMachine == COFF::IMAGE_FILE_MACHINE_UNKNOWN ||
       LibMachine == COFF::IMAGE_FILE_MACHINE_ARM64 ||
       LibMachine == COFF::IMAGE_FILE_MACHINE_AMD64))
    Diag.fatal(1392,
               "Incompatible object type found. Did you mean /machine:arm64x "
               "or /machine:arm64ec?",
               Shown);
  if (LibMachine == COFF::IMAGE_FILE_MACHINE_UNKNOWN)
    LibMachine = FileMachine;
  else if (!machineMatches(LibMachine, FileMachine))
    Diag.fatal(1112,
               "module machine type '" + lnkMachineName(FileMachine, false) +
                   "' conflicts with target machine type '" +
                   lnkMachineName(LibMachine, true) + "'",
               Shown);
}

// Stops at an input file that is no object (LNK1107, LNK1136, LNK1106).
static void checkInputFile(MemoryBufferRef MB, StringRef Shown, LibDiag &Diag) {
  file_magic Magic = identify_magic(MB.getBuffer());
  if (Magic == file_magic::bitcode || Magic == file_magic::archive ||
      Magic == file_magic::windows_resource ||
      Magic == file_magic::coff_import_library)
    return;
  if (std::optional<COFFInputError> E = checkCOFFInput(MB.getBuffer()))
    Diag.fatal(E->Code, E->Text, Shown);
  if (Magic == file_magic::coff_object)
    return;
  // An object of cl /GL: lib.exe takes it, but no linker of ours can read it.
  Diag.os() << Shown
            << ": not a COFF object, bitcode, archive, import library or "
               "resource file\n";
  exit(1);
}

namespace {
struct LibMember {
  NewArchiveMember Member;
  // The name in messages: without directory, "x.lib(a.obj)" from a library.
  std::string Shown;
};
} // namespace

static void addMember(std::vector<LibMember> &Members,
                      COFF::MachineTypes &LibMachine, MemoryBufferRef MB,
                      StringRef LibName, LibDiag &Diag) {
  std::string Shown = sys::path::filename(MB.getBufferIdentifier()).str();
  if (!LibName.empty())
    Shown = (sys::path::filename(LibName) + "(" + Shown + ")").str();

  // Mixing normal objects and LTO bitcode files is fine as long as they
  // have the same machine type. A member of a library that is no object is
  // copied as it is (lib.exe too).
  // FIXME: Once lld-link rejects multiple resource .obj files:
  // Call convertResToCOFF() on .res files and add the resulting
  // COFF file to the .lib output instead of adding the .res file, and remove
  // this check. See PR42180.
  file_magic Magic = identify_magic(MB.getBuffer());
  if (Magic == file_magic::coff_object || Magic == file_magic::bitcode) {
    Expected<COFF::MachineTypes> Machine = Magic == file_magic::coff_object
                                               ? getCOFFFileMachine(MB)
                                               : getBitcodeFileMachine(MB);
    if (!Machine) {
      consumeError(Machine.takeError());
      Diag.fatal(1136, "invalid or corrupt file", Shown);
    }
    checkMachine(*Machine, LibMachine, Shown, Diag);
  }
  Members.push_back({NewArchiveMember(MB), std::move(Shown)});
}

// lib.exe takes names that differ in case for one file.
static std::string fileKey(StringRef Name) {
#ifdef _WIN32
  return Name.lower();
#else
  return Name.str();
#endif
}

// LNK4006 for a symbol an earlier member defines: the archive's symbol table
// names the earlier one. As lib.exe 14.51 (measured, F234), COMMON and weak
// symbols do not count, nor does a pair of COMDATs that may be merged. Bitcode
// is not looked at.
static void reportDuplicateSymbols(ArrayRef<LibMember> Members,
                                   COFF::MachineTypes LibMachine,
                                   LibDiag &Diag) {
  struct Definition {
    size_t Member;
    bool Mergeable;
  };
  StringMap<Definition> Defined;
  for (size_t I = 0; I != Members.size(); ++I) {
    MemoryBufferRef MB = Members[I].Member.Buf->getMemBufferRef();
    // In an ARM64EC or ARM64X library ARM64 code has its own symbols.
    auto Add = [&](StringRef Name, bool Mergeable, unsigned Machine) {
      std::string Key = Name.str();
      if (COFF::isArm64EC(LibMachine) &&
          Machine == COFF::IMAGE_FILE_MACHINE_ARM64)
        Key.insert(0, 1, '\0');
      auto [It, New] = Defined.try_emplace(Key, Definition{I, Mergeable});
      if (New || It->second.Member == I ||
          (Mergeable && It->second.Mergeable))
        return;
      Diag.warn(4006,
                libimplib::linkSymbolName(Name) + " already defined in " +
                    Members[It->second.Member].Shown +
                    "; second definition ignored",
                Members[I].Shown);
    };
    file_magic Magic = identify_magic(MB.getBuffer());
    if (Magic == file_magic::coff_import_library) {
      COFFImportFile File(MB);
      for (const BasicSymbolRef &S : File.symbols()) {
        std::string Name;
        raw_string_ostream OS(Name);
        if (Error E = S.printName(OS)) {
          consumeError(std::move(E));
          continue;
        }
        Add(Name, false, File.getMachine());
      }
      continue;
    }
    if (Magic != file_magic::coff_object)
      continue;
    Expected<std::unique_ptr<COFFObjectFile>> Obj = COFFObjectFile::create(MB);
    if (!Obj) {
      consumeError(Obj.takeError());
      continue;
    }
    DenseSet<int32_t> MergeableSections;
    for (const SymbolRef &S : (*Obj)->symbols()) {
      COFFSymbolRef C = (*Obj)->getCOFFSymbol(S);
      if (C.isSectionDefinition()) {
        const coff_aux_section_definition *Aux = C.getSectionDefinition();
        if (Aux && Aux->Selection &&
            Aux->Selection != COFF::IMAGE_COMDAT_SELECT_NODUPLICATES)
          MergeableSections.insert(C.getSectionNumber());
        continue;
      }
      if (!C.isExternal() || C.isUndefined() || C.isCommon())
        continue;
      Expected<StringRef> Name = (*Obj)->getSymbolName(C);
      if (!Name) {
        consumeError(Name.takeError());
        continue;
      }
      Add(*Name, MergeableSections.contains(C.getSectionNumber()),
          (*Obj)->getMachine());
    }
  }
}

// An output that cannot be written: LNK1104, or the writer's own error.
[[noreturn]] static void writeError(Error E, StringRef Path, LibDiag &Diag) {
  std::string Text;
  bool CannotOpen = false;
  handleAllErrors(std::move(E), [&](const ErrorInfoBase &EI) {
    std::error_code EC = EI.convertToErrorCode();
    CannotOpen |= EC == errc::no_such_file_or_directory ||
                  EC == errc::permission_denied || EC == errc::is_a_directory ||
                  EC == errc::read_only_file_system;
    Text = EI.message();
  });
  if (CannotOpen)
    Diag.fatal(1104, "cannot open file '" + Path + "'");
  Diag.os() << Path << " : fatal error: " << Text << "\n";
  exit(1);
}

// The time stamp of what /DEF writes (the import library's members and archive
// headers, the .exp). lib.exe 14.51 (measured, x64, x86, ARM64EC, ARM64X; with
// and without objects) writes the current time; under /Brepro or
// /experimental:deterministic a content hash, date -1 and FFFFFFFF, which an
// empty result stands for. SOURCE_DATE_EPOCH replaces the current time as in
// lld-link.
static std::optional<uint32_t> getDefTimeStamp(const opt::InputArgList &Args,
                                               LibDiag &Diag) {
  if (Args.hasArg(OPT_repro, OPT_repro_arg))
    return std::nullopt;
  for (auto *Arg : Args.filtered(OPT_experimental))
    if (StringRef(Arg->getValue()).equals_insensitive("deterministic"))
      return std::nullopt;
  uint32_t Time;
  if (std::optional<std::string> Epoch =
          sys::Process::GetEnv("SOURCE_DATE_EPOCH")) {
    if (StringRef(*Epoch).getAsInteger(0, Time)) {
      Diag.os() << "invalid SOURCE_DATE_EPOCH timestamp: " << *Epoch
                << ".  Expected 32-bit integer\n";
      exit(1);
    }
  } else {
    Time = static_cast<uint32_t>(time(nullptr));
  }
  return Time;
}

// Writes the .exp and the import library, the .exp first as lib.exe does (its
// LNK1104 names the .exp).
static void writeDefOutput(StringRef OutputPath, StringRef DllName,
                           ArrayRef<COFFShortExport> Imports,
                           ArrayRef<COFFShortExport> NativeImports,
                           ArrayRef<COFFShortExport> Exports,
                           COFF::MachineTypes LibMachine, bool DefOnly,
                           StringRef DefPath, StringRef Directives,
                           StringRef Argv0, std::optional<uint32_t> TimeStamp,
                           LibDiag &Diag,
                           const StringSet<> *AsWritten = nullptr) {
  SmallString<128> ExpPath(OutputPath);
  sys::path::replace_extension(ExpPath, ".exp");
  const StringRef Where = DefPath.empty() ? StringRef("LINK") : DefPath;
  warnRepeatedExports(Exports, Where, Diag);
  Diag.os() << "   Creating library " << OutputPath << " and object " << ExpPath
            << "\n";
  checkDuplicateOrdinals(Exports, Where, Diag);
  if (Error E = libimplib::writeLinkExportFile(
          ExpPath, DllName, Exports, NativeImports, LibMachine, DefOnly,
          DefPath, Directives, Argv0, TimeStamp.value_or(0xFFFFFFFF),
          AsWritten))
    writeError(std::move(E), ExpPath, Diag);
  COFFImportLibraryStyle Style = getOpenRTImportLibraryStyle();
  Style.TimeStamp = TimeStamp;
  if (Error E = writeImportLibrary(DllName, OutputPath, Imports, LibMachine,
                                   /*MinGW=*/false, NativeImports, &Style)) {
    sys::fs::remove(ExpPath);
    writeError(std::move(E), OutputPath, Diag);
  }
}

// lib.exe 14.51 (probed): the name is used without its directory.
static void warnDroppedDir(StringRef DefPath, const COFFModuleDefinition &Def,
                           LibDiag &Diag) {
  if (Def.DroppedDirLine)
    Diag.warn(4093,
              Twine("Drive/Directory component ignored in '") +
                  (Def.IsDll ? "LIBRARY" : "NAME") + "' statement",
              (DefPath + "(" + Twine(Def.DroppedDirLine) + ")").str());
}

// LIB-DEF-FROMOBJ: link /LIB /DEF[:file] [/NAME:dll] [/EXPORT:x] objs...
// writes <out>.lib (import library) and <out>.exp (exports object). Exports:
// the .def EXPORTS, the objects' /EXPORT directives and /EXPORT options. DLL
// name: .def LIBRARY, else /NAME, else <out stem>.dll. Output: /OUT, else the
// first object's stem. Machine: /MACHINE, else the objects, else x64 with
// LNK4068 (as link.exe).
static int linkStyleImportLibrary(opt::InputArgList &Args,
                                  ArrayRef<StringRef> Inputs,
                                  COFF::MachineTypes LibMachine,
                                  std::string OutputPath, StringRef Argv0,
                                  std::optional<uint32_t> TimeStamp,
                                  LibDiag &Diag) {
  std::vector<COFFShortExport> Exports;
  std::string DllName;
  std::string DefPath, Directives;
  if (auto *A = Args.getLastArg(OPT_deffile))
    DefPath = A->getValue(); // "/DEF:" is "/DEF"
  if (!DefPath.empty()) {
    COFF::MachineTypes DefMachine = LibMachine;
    if (DefMachine == COFF::IMAGE_FILE_MACHINE_UNKNOWN)
      DefMachine = COFF::IMAGE_FILE_MACHINE_AMD64;
    COFFModuleDefinition Def =
        parseDefFile(DefPath, DefMachine, /*AddUnderscores=*/true, Diag);
    warnDroppedDir(DefPath, Def, Diag);
    Directives = getCOFFExpDirectives(Def);
    Exports = std::move(Def.Exports);
    DllName = Def.OutputFile;
  }

  BumpPtrAllocator Alloc;
  StringSaver Saver(Alloc);
  std::vector<StringRef> SearchPaths = getSearchPaths(&Args, Saver);
  std::vector<std::unique_ptr<MemoryBuffer>> MBs;
  std::vector<COFFShortExport> DirectiveExports;
  StringSet<> Defined;
  bool AllCoff = true, AnyInput = false, AnyObject = false;
  std::vector<LibMember> Objects;
  std::string FirstInput;
  for (StringRef Input : Inputs) {
    std::string Path = findInputFile(Input, SearchPaths);
    if (Path.empty())
      Diag.fatal(1181, "cannot open input file '" + Input + "'");
    ErrorOr<std::unique_ptr<MemoryBuffer>> MOrErr = MemoryBuffer::getFile(
        Path, /*IsText=*/false, /*RequiresNullTerminator=*/false);
    if (!MOrErr)
      Diag.fatal(1104, "cannot open file '" + Path + "'");
    MemoryBufferRef MBRef = (*MOrErr)->getMemBufferRef();
    std::string Shown = sys::path::filename(Path).str();
    checkInputFile(MBRef, Shown, Diag);
    if (FirstInput.empty())
      FirstInput = Path;
    if (identify_magic(MBRef.getBuffer()) != file_magic::archive) {
      addMember(Objects, LibMachine, MBRef, "", Diag);
      AnyObject = true;
    }
    if (Error E = libimplib::collectDirectiveExports(MBRef, DirectiveExports))
      Diag.fatal(1161, toString(std::move(E)), Shown);
    AnyInput = true;
    AllCoff &= libimplib::collectDefinedSymbols(MBRef, Defined);
    MBs.push_back(std::move(*MOrErr));
  }
  if (AnyInput && !AnyObject)
    Diag.warn(4001, "no object files specified; libraries used");
  reportDuplicateSymbols(Objects, LibMachine, Diag);
  // lib.exe 14.51 (probed, F224): the exports in the order .def, /EXPORT,
  // directives; it numbers the import library's members in that order.
  std::vector<libimplib::ExportOrigin> Origins(Exports.size(),
                                               libimplib::ExportOrigin::Def);
  for (auto *A : Args.filtered(OPT_export)) {
    COFFShortExport E;
    StringRef Spec = A->getValue();
    if (Error Err = libimplib::parseExportSpec(Spec, E)) {
      consumeError(std::move(Err));
      size_t At = Spec.find(",@");
      StringRef Ordinal =
          At == StringRef::npos ? "" : Spec.substr(At + 2).split(',').first;
      unsigned N = 0;
      if (At != StringRef::npos &&
          (Ordinal.getAsInteger(0, N) || N == 0 || N > 0xFFFF))
        Diag.fatal(1119, "invalid ordinal number '" + Ordinal + "'");
      Diag.fatal(1161, "invalid export specification");
    }
    Exports.push_back(std::move(E));
    Origins.push_back(libimplib::ExportOrigin::Option);
  }
  for (COFFShortExport &E : DirectiveExports) {
    Exports.push_back(std::move(E));
    Origins.push_back(libimplib::ExportOrigin::Directive);
  }
  if (LibMachine == COFF::IMAGE_FILE_MACHINE_UNKNOWN) {
    Diag.warn(4068, "/MACHINE not specified; defaulting to X64");
    LibMachine = COFF::IMAGE_FILE_MACHINE_AMD64;
  }
  // lib.exe 14.51 (measured): /EXPORT options and directives name their symbol as written; the x86 "_" comes in prepareLinkImports.

  if (OutputPath.empty() && !DefPath.empty()) {
    OutputPath = (sys::path::stem(DefPath) + ".lib").str();
  } else if (OutputPath.empty()) {
    SmallString<128> P(FirstInput.empty()
                           ? (DllName.empty() ? std::string("a.lib") : DllName)
                           : FirstInput);
    if (!FirstInput.empty() || !DllName.empty())
      sys::path::replace_extension(P, ".lib");
    OutputPath = std::string(P);
  }
  if (DllName.empty())
    DllName = getNameOption(Args, Diag);
  if (DllName.empty()) {
    if (!DefPath.empty()) {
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
  if (AnyInput && AllCoff && !COFF::isArm64EC(LibMachine)) {
    unsigned N = libimplib::reportUnresolvedExports(
        Exports, Origins, Defined, LibMachine, DefPath, Diag);
    if (N)
      Diag.fatal(1120, Twine(N) + " unresolved externals", OutputPath);
  }

  // F224: the import library as link.exe writes it (order met, hints,
  // imports by ordinal, link layout); the .exp as lld-link writes it.
  std::vector<COFFShortExport> Imports = Exports;
  StringSet<> AsWritten = Defined;
  for (size_t I = 0; I != Exports.size(); ++I)
    if (Origins[I] == libimplib::ExportOrigin::Directive)
      AsWritten.insert(Exports[I].Name);
  libimplib::prepareLinkImports(Imports, LibMachine, /*DefOnly=*/false,
                                LibMachine == COFF::IMAGE_FILE_MACHINE_ARM64EC,
                                &AsWritten);
  writeDefOutput(OutputPath, DllName, Imports, {}, Exports, LibMachine,
                 /*DefOnly=*/false, DefPath, Directives, Argv0, TimeStamp,
                 Diag, &AsWritten);
  return 0;
}

// /WX:nnnn[,nnnn] and /IGNORE:nnnn[,nnnn]: numbers 4000-4999 only. lib.exe
// 14.51 (measured, F234; as link.exe) checks them before it reads /NOLOGO:
// the logo comes first in any case.
static SmallVector<unsigned, 4>
parseWarningNumbers(const opt::InputArgList &Args, const opt::Arg *A,
                    LibDiag &Diag, function_ref<void()> PrintLogo) {
  StringRef Value = A->getValue();
  auto Fail = [&](unsigned Code, StringRef What) {
    PrintLogo();
    Diag.fatal(Code, What + " specified with option '" +
                         Args.getArgString(A->getIndex()) + "'");
  };
  if (Value.empty() || Value.front() == ',')
    Fail(1146, "no argument");
  SmallVector<unsigned, 4> Codes;
  SmallVector<StringRef, 4> Items;
  Value.split(Items, ',');
  for (StringRef Item : Items) {
    unsigned Code = 0;
    // llvm-lib's own name; its warning is gone (lib.exe gives none).
    if (A->getOption().matches(OPT_ignore) && Item == "emptyoutput")
      continue;
    if (Item.empty() || Item.front() == '0' ||
        !llvm::all_of(Item, [](char C) { return isDigit(C); }) ||
        Item.getAsInteger(10, Code) || Code < 4000 || Code > 4999)
      Fail(1147, "invalid number");
    Codes.push_back(Code);
  }
  return Codes;
}

int llvm::libDriverMain(ArrayRef<const char *> ArgsArr) {
  BumpPtrAllocator Alloc;
  StringSaver Saver(Alloc);

  // Parse command line arguments.
  SmallVector<const char *, 20> NewArgs(ArgsArr);
  cl::ExpandResponseFiles(Saver, cl::TokenizeWindowsCommandLine, NewArgs);
  ArgsArr = NewArgs;

  // F234: lib.exe writes everything, messages too, to stdout and ends every
  // line with CRLF (measured: 14.51, pipe and file).
  CRLFOStream Out(outs());
  LibDiag Diag(Out);

  LibOptTable Table;
  unsigned MissingIndex;
  unsigned MissingCount;
  opt::InputArgList Args =
      Table.ParseArgs(ArgsArr.slice(1), MissingIndex, MissingCount);

  // LOGO-OPENRT: lib.exe (14.51, also as link /lib) prints its logo on stdout,
  // two lines and an empty one, first in every run without /nologo (no input,
  // /?, /list, errors too); it reads no LINK/_LINK_ for it. Ours is worded as
  // our own (llvm::getOpenRTLogo).
  bool LogoPrinted = false;
  auto PrintLogo = [&] {
    if (std::exchange(LogoPrinted, true))
      return;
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
  };
  if (!Args.hasArg(OPT_nologo))
    PrintLogo();

  if (MissingCount)
    Diag.fatal(1146, Twine("no argument specified with option '") +
                         Args.getArgString(MissingIndex) + "'");

  // /WX, /WX:NO, /WX:nnnn: the last sets the mode, the numbers add up.
  for (auto *Arg : Args.filtered(OPT_ignore, OPT_WX, OPT_WX_no, OPT_WX_list,
                                 OPT_libpath)) {
    const opt::Option &O = Arg->getOption();
    if (O.matches(OPT_libpath)) {
      if (Arg->getValue()[0] == '\0') {
        PrintLogo();
        Diag.fatal(1146, Twine("no argument specified with option '") +
                             Args.getArgString(Arg->getIndex()) + "'");
      }
    } else if (O.matches(OPT_ignore)) {
      for (unsigned Code : parseWarningNumbers(Args, Arg, Diag, PrintLogo))
        Diag.ignoreWarning(Code);
    } else if (O.matches(OPT_WX_list)) {
      for (unsigned Code : parseWarningNumbers(Args, Arg, Diag, PrintLogo))
        Diag.addWarningAsError(Code);
      Diag.setWXMode(LibDiag::WXMode::Listed);
    } else {
      Diag.setWXMode(O.matches(OPT_WX) ? LibDiag::WXMode::All
                                       : LibDiag::WXMode::Off);
    }
  }

  // The input files; before them, in command-line order, unknown options: "-x",
  // or a "/x" that is no existing file, is LNK4044. "@file" is left when the
  // response file does not exist.
  std::vector<StringRef> Inputs;
  for (auto *Arg : Args) {
    StringRef Text = Args.getArgString(Arg->getIndex());
    if (!Arg->getOption().matches(OPT_INPUT) &&
        !Arg->getOption().matches(OPT_UNKNOWN)) {
      checkOption(*Arg, Text, Diag);
    } else if (Arg->getOption().matches(OPT_UNKNOWN) ||
               (Text.starts_with("/") && !sys::fs::exists(Text))) {
      Diag.warn(4044,
                "unrecognized option '/" + Text.drop_front() + "'; ignored");
    } else if (Text.starts_with("@") && !sys::fs::exists(Text)) {
      Diag.fatal(1104, "cannot open file '" + Text.drop_front() + "'");
    } else {
      Inputs.push_back(Text);
    }
  }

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

  // get output library path, if any
  std::string OutputPath;
  if (auto *Arg = Args.getLastArg(OPT_out)) {
    OutputPath = Arg->getValue();
  }

  COFF::MachineTypes LibMachine = COFF::IMAGE_FILE_MACHINE_UNKNOWN;
  if (auto *Arg = Args.getLastArg(OPT_machine)) {
    auto [Value, Extra] = StringRef(Arg->getValue()).split(',');
    LibMachine = getMachineType(Value);
    if (LibMachine == COFF::IMAGE_FILE_MACHINE_ARMNT)
      Diag.fatal(1423, "ARM32 is no longer a supported target platform");
    if (LibMachine == COFF::IMAGE_FILE_MACHINE_UNKNOWN ||
        LibMachine == COFF::IMAGE_FILE_MACHINE_R4000) {
      Diag.warn(4012, "invalid value '" + Value +
                          "', must be 'ARM64, ARM64X, EBC, X64, or X86'; "
                          "option ignored");
      LibMachine = COFF::IMAGE_FILE_MACHINE_UNKNOWN;
    } else if (!Extra.empty()) {
      Diag.warn(4056, Twine("extra arguments ignored for option '") +
                          Args.getArgString(Arg->getIndex()) + "'");
    }
  }

  const std::vector<StringRef> SearchPaths = getSearchPaths(&Args, Saver);
  writeRepro(Args, Inputs, SearchPaths, Diag, PrintLogo);

  std::optional<uint32_t> TimeStamp;
  if (Args.hasArg(OPT_deffile, OPT_deffile_bare))
    TimeStamp = getDefTimeStamp(Args, Diag);

  // LIB-DEF-FROMOBJ: link.exe semantics for bare /DEF, or /DEF:file together
  // with objects or /EXPORT. A /DEF:file alone keeps the llvm-lib path below.
  StringRef DefPath = Args.getLastArgValue(OPT_deffile);
  if (Args.hasArg(OPT_deffile_bare) ||
      (Args.hasArg(OPT_deffile) &&
       (DefPath.empty() || !Inputs.empty() || Args.hasArg(OPT_export))))
    return linkStyleImportLibrary(Args, Inputs, LibMachine, OutputPath,
                                  ArgsArr[0], TimeStamp, Diag);

  // create an import library
  if (Args.hasArg(OPT_deffile)) {
    if (LibMachine == COFF::IMAGE_FILE_MACHINE_UNKNOWN) {
      Diag.warn(4068, "/MACHINE not specified; defaulting to X64");
      LibMachine = COFF::IMAGE_FILE_MACHINE_AMD64;
    }
    if (OutputPath.empty())
      OutputPath = (sys::path::stem(DefPath) + ".lib").str();

    // F224: names as written; prepareLinkImports decorates them as lib.exe.
    COFFModuleDefinition Def =
        parseDefFile(DefPath, LibMachine, /*AddUnderscores=*/false, Diag);

    warnDroppedDir(DefPath, Def, Diag);

    std::vector<COFFShortExport> NativeExports;
    std::string OutputFile = Def.OutputFile;
    if (OutputFile.empty())
      OutputFile = getNameOption(Args, Diag);
    if (OutputFile.empty()) {
      // lib.exe 14.51 (probed, F224): the .def's stem without LIBRARY.
      SmallString<128> P(sys::path::filename(DefPath));
      sys::path::replace_extension(P, ".dll");
      OutputFile = std::string(P);
    }
    std::string Directives = getCOFFExpDirectives(Def);

    if (isArm64EC(LibMachine) && Args.hasArg(OPT_nativedeffile)) {
      COFFModuleDefinition NativeDef = parseDefFile(
          Args.getLastArgValue(OPT_nativedeffile),
          COFF::IMAGE_FILE_MACHINE_ARM64, /*AddUnderscores=*/true, Diag);
      NativeExports = std::move(NativeDef.Exports);
      OutputFile = std::move(NativeDef.OutputFile);
    }

    // F224: lib.exe 14.51 /DEF (probed) writes the import library as
    // link.exe does (lld-link's writer and rules: "name @n" is imported by
    // ordinal, hints are name-table indexes) and the .exp beside it, after
    // "Creating library"; ARM64EC: the pair X.exp and X.a64n.exp.
    std::vector<COFFShortExport> Imports = Def.Exports;
    libimplib::prepareLinkImports(Imports, LibMachine, /*DefOnly=*/true,
                                  LibMachine ==
                                          COFF::IMAGE_FILE_MACHINE_ARM64EC &&
                                      NativeExports.empty());
    if (!NativeExports.empty())
      libimplib::prepareLinkImports(NativeExports,
                                    COFF::IMAGE_FILE_MACHINE_ARM64,
                                    /*DefOnly=*/true, /*ZeroHints=*/false);
    writeDefOutput(OutputPath, OutputFile, Imports, NativeExports, Def.Exports,
                   LibMachine, /*DefOnly=*/true, DefPath, Directives,
                   ArgsArr[0], TimeStamp, Diag);
    return 0;
  }

  // /LIST before /EXTRACT, that before /REMOVE. The last /EXTRACT counts.
  const bool IsList = Args.hasArg(OPT_lst, OPT_lst_file);
  if (const opt::Arg *A = Args.getLastArg(OPT_extract); A && !IsList) {
    doExtract(A->getValue(), OutputPath, Inputs, SearchPaths, Diag);
    return 0;
  }

  // Without input files lib.exe does nothing and says nothing.
  if (Inputs.empty() && !Args.hasArg(OPT_llvmlibempty))
    return 0;

  if (IsList) {
    doList(Inputs, SearchPaths, Args.getLastArgValue(OPT_lst_file), Diag);
    return 0;
  }

  // lib.exe 14.51 (measured, F234) writes the members of the libraries, in
  // command-line order, then the objects in reverse order. The members of each
  // library are reversed too; a library that is the only input stays as it is.
  // An object replaces the library members of the same name: LIB x.lib a.obj
  // updates a.obj in x.lib.
  std::vector<std::unique_ptr<MemoryBuffer>> MBs;
  std::vector<std::unique_ptr<object::Archive>> Archives;
  StringSet<> Seen;
  std::vector<LibMember> Objects, Members;

  for (StringRef Input : Inputs) {
    std::string Path = findInputFile(Input, SearchPaths);
    // (A library that would be updated is the output.)
    if (Path.empty() && OutputPath.empty() &&
        Input.ends_with_insensitive(".lib"))
      Diag.fatal(1104, "cannot open file '" + Input + "'");
    if (Path.empty())
      Diag.fatal(1181, "cannot open input file '" + Input + "'");

    // The first input names the output.
    if (OutputPath.empty()) {
      SmallString<128> P(Path);
      sys::path::replace_extension(P, ".lib");
      OutputPath = std::string(P);
    }

    // Open a file. A library that is updated in place is read into memory:
    // Windows does not replace a file that is mapped.
    bool IsOutput = false;
    if (sys::fs::equivalent(Path, OutputPath, IsOutput))
      IsOutput = false;
    ErrorOr<std::unique_ptr<MemoryBuffer>> MOrErr = MemoryBuffer::getFile(
        Path, /*IsText=*/false, /*RequiresNullTerminator=*/false,
        /*IsVolatile=*/IsOutput);
    if (!MOrErr)
      Diag.fatal(1104, "cannot open file '" + Path + "'");
    MemoryBufferRef MBRef = (*MOrErr)->getMemBufferRef();
    const bool IsArchive =
        identify_magic(MBRef.getBuffer()) == file_magic::archive;
    std::string Shown = sys::path::filename(Path).str();

    // Input files are uniquified by pathname. If you specify the exact same
    // path more than once, all but the first one are ignored.
    //
    // Note that there's a loophole in the rule; you can prepend `.\` or
    // something like that to a path to make it look different, and they are
    // handled as if they were different files. This behavior is compatible with
    // Microsoft lib.exe.
    if (!Seen.insert(fileKey(Path)).second) {
      if (!IsArchive)
        Diag.warn(4042, "object specified more than once; extras ignored",
                  Shown);
      continue;
    }
    checkInputFile(MBRef, Shown, Diag);

    // Take the ownership of the file buffer to keep the file open.
    MBs.push_back(std::move(*MOrErr));

    if (!IsArchive) {
      addMember(Objects, LibMachine, MBRef, "", Diag);
      continue;
    }

    // A library is not a member: its members are added.
    auto BadLibrary = [&](Error E) {
      consumeError(std::move(E));
      Diag.fatal(1107,
                 "invalid or corrupt file: cannot read at 0x" +
                     utohexstr(MBRef.getBufferSize()),
                 Shown);
    };
    Error Err = Error::success();
    Archives.push_back(std::make_unique<object::Archive>(MBRef, Err));
    if (Err)
      BadLibrary(std::move(Err));
    size_t First = Members.size();
    for (auto &C : Archives.back()->children(Err)) {
      Expected<MemoryBufferRef> ChildMB = C.getMemoryBufferRef();
      if (!ChildMB)
        BadLibrary(ChildMB.takeError());
      addMember(Members, LibMachine, *ChildMB, Path, Diag);
    }
    if (Err)
      BadLibrary(std::move(Err));
    std::reverse(Members.begin() + First, Members.end());
  }

  if (OutputPath.empty()) {
    Diag.os() << "no output path given, and cannot infer with no inputs\n";
    return 1;
  }

  // /REMOVE:member (measured, F247), of the libraries only, every member of the
  // name.
  auto RemoveMembers = [&] {
    for (const std::string &Name : Args.getAllArgValues(OPT_remove)) {
      const size_t Size = Members.size();
      llvm::erase_if(Members, [&](const LibMember &M) {
        return StringRef(M.Member.MemberName).equals_insensitive(Name);
      });
      if (Members.size() == Size)
        warnNoMember(Name, Diag);
    }
    if (Args.hasArg(OPT_remove) && Members.empty() && Objects.empty())
      Diag.fatal(1160, "library with zero objects not allowed");
  };

  bool IsVerbose = Args.hasArg(OPT_verbose);
  if (Seen.size() == 1 && Objects.empty()) {
    std::reverse(Members.begin(), Members.end());
    RemoveMembers();
    IsVerbose &= Args.hasArg(OPT_remove);
  } else {
    StringMap<bool> Replaced;
    for (const LibMember &O : Objects)
      Replaced.try_emplace(fileKey(O.Member.MemberName), false);
    llvm::erase_if(Members, [&](const LibMember &M) {
      auto It = Replaced.find(fileKey(M.Member.MemberName));
      if (It == Replaced.end())
        return false;
      It->second = true;
      return true;
    });
    for (const LibMember &O : Objects)
      if (Replaced.lookup(fileKey(O.Member.MemberName)))
        Out << "Replacing " << O.Member.MemberName << "\n";
    RemoveMembers();
    std::move(Objects.rbegin(), Objects.rend(), std::back_inserter(Members));
    reportDuplicateSymbols(Members, LibMachine, Diag);
  }
  if (IsVerbose)
    for (const LibMember &M : Members)
      Out << "Appending " << M.Member.MemberName << "\n";

  std::vector<NewArchiveMember> NewMembers;
  for (LibMember &M : Members)
    NewMembers.push_back(std::move(M.Member));

  bool Thin = Args.hasArg(OPT_llvmlibthin);
  if (Thin) {
    for (NewArchiveMember &Member : NewMembers) {
      if (sys::path::is_relative(Member.MemberName)) {
        Expected<std::string> PathOrErr =
            computeArchiveRelativePath(OutputPath, Member.MemberName);
        if (PathOrErr)
          Member.MemberName = Saver.save(*PathOrErr);
      }
    }
  }

  auto Symtab = Args.hasFlag(OPT_llvmlibindex, OPT_llvmlibindex_no,
                             /*default=*/true)
                    ? SymtabWritingMode::NormalSymtab
                    : SymtabWritingMode::NoSymtab;

  if (Error E = writeArchive(
          OutputPath, NewMembers, Symtab,
          Thin ? object::Archive::K_GNU : object::Archive::K_COFF,
          /*Deterministic=*/true, Thin, nullptr, COFF::isArm64EC(LibMachine)))
    writeError(std::move(E), OutputPath, Diag);

  return 0;
}
