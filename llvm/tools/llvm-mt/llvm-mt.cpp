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
// MT-OPTIONS: the options, the checks and their order, the messages (on
// standard output), the exit code (31 for every error) and the files are those
// of mt.exe (observed, SDK 10.0.26100). Not there: what makes a manifest out of
// something else (/rgs, /tlb, /winmd, /managedassemblyname), which is an error
// of our own.
//
//===---------------------------------------------------------------------===//

#include "llvm/ADT/StringExtras.h"
#include "llvm/ADT/StringSet.h"
#include "llvm/Config/llvm-config.h" // for LLVM_ON_UNIX
#include "llvm/Option/Arg.h"
#include "llvm/Option/ArgList.h"
#include "llvm/Option/Option.h"
#include "llvm/Support/Base64.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/ConvertUTF.h"
#include "llvm/Support/Error.h"
#include "llvm/Support/FileOutputBuffer.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/LLVMDriver.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/PrettyStackTrace.h"
#include "llvm/Support/Process.h"
#include "llvm/Support/SHA1.h"
#include "llvm/Support/Signals.h"
#include "llvm/Support/WithColor.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/WindowsManifest/WindowsManifestMerger.h"

#include <array>
#include <optional>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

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

static constexpr int ErrorExitCode = 31;

/// What mt.exe has no message for, or what this tool does not do.
[[noreturn]] static void reportError(const Twine &Msg) {
  outs().flush();
  WithColor::error(errs(), "llvm-mt") << Msg << '\n';
  exit(ErrorExitCode);
}

/// A message of mt.exe, with its line ends. \p Where is the program or a file.
[[noreturn]] static void mtError(const Twine &Where, const Twine &Text) {
  outs() << "\r\n" << Where << " : " << Text << "\r\r\n";
  outs().flush();
  exit(ErrorExitCode);
}

[[noreturn]] static void usageError(StringRef Code, const Twine &Text) {
  mtError("mt.exe", "command line error " + Code + ": " + Text +
                        "  Use the /? option for help on usage and samples.");
}

[[noreturn]] static void missingOption(const Twine &Name) {
  usageError("c1010008", "Missing command-line option \"" + Name + "\".");
}

/// A path as mt.exe writes it in messages and in a .cdf file.
static std::string fullPath(StringRef File) {
  SmallString<256> Path(File);
  (void)sys::fs::make_absolute(Path);
  sys::path::remove_dots(Path, /*remove_dot_dot=*/true);
  sys::path::native(Path);
#ifdef _WIN32
  if (!Path.starts_with("\\\\"))
    return ("\\\\?\\" + Path).str();
#endif
  return std::string(Path);
}

/// The system's text for a file that cannot be read or written.
static std::string systemText(std::error_code EC, StringRef File) {
  if (EC == std::errc::no_such_file_or_directory) {
    StringRef Parent = sys::path::parent_path(File);
    if (!Parent.empty() && !sys::fs::is_directory(Parent))
      return "The system cannot find the path specified.";
    return "The system cannot find the file specified.";
  }
  if (EC == std::errc::permission_denied || EC == std::errc::is_a_directory)
    return "Access is denied.";
  return EC.message();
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
    if (ID.empty())
      mtError("mt.exe", "command line error c1010011: -inputresource or "
                        "-outputresource or -updateresource specified with "
                        "nothing after the semicolon.");
    ID.consume_front("#");
    if (ID.getAsInteger(10, R.ID) || R.ID > 0xffff)
      mtError("mt.exe",
              "command line error c10100bb: An invalid resource ID was "
              "specified. Use the /? option for help on usage and samples.");
  }
  R.File = File.str();
  return R;
}

#ifdef _WIN32
static std::string windowsText(DWORD Code) {
  wchar_t *Wide = nullptr;
  DWORD Size = ::FormatMessageW(
      FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
          FORMAT_MESSAGE_IGNORE_INSERTS,
      nullptr, Code, 0, reinterpret_cast<wchar_t *>(&Wide), 0, nullptr);
  std::string Text;
  if (Size)
    convertWideToUTF8(std::wstring(Wide, Size), Text);
  ::LocalFree(Wide);
  return StringRef(Text).rtrim().str();
}
#endif

/// Read a manifest of an executable image; null if it does not have it, with
/// the reason in \p Why.
static std::unique_ptr<MemoryBuffer> readResource(const ManifestResource &R,
                                                  std::string &Why) {
#ifdef _WIN32
  SmallVector<wchar_t, 128> Path;
  if (R.File.empty()) {
    Why = "Access is denied.";
    return nullptr;
  }
  if (std::error_code EC = sys::windows::widenPath(R.File, Path)) {
    Why = EC.message();
    return nullptr;
  }
  HMODULE Module = ::LoadLibraryExW(
      Path.data(), nullptr,
      LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_IMAGE_RESOURCE);
  if (!Module) {
    DWORD Code = ::GetLastError();
    Why = Code == ERROR_BAD_EXE_FORMAT
              ? "The binary is not a valid Windows image."
              : windowsText(Code);
    return nullptr;
  }
  std::unique_ptr<MemoryBuffer> Buffer;
  HRSRC Info = ::FindResourceW(Module, MAKEINTRESOURCEW(R.ID),
                               MAKEINTRESOURCEW(/*RT_MANIFEST*/ 24));
  HGLOBAL Data = Info ? ::LoadResource(Module, Info) : nullptr;
  if (Data)
    Buffer = MemoryBuffer::getMemBufferCopy(
        StringRef(static_cast<const char *>(::LockResource(Data)),
                  ::SizeofResource(Module, Info)),
        R.File);
  else
    Why = windowsText(::GetLastError());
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
  auto Fail = [&](const std::string &Why) {
    mtError("mt.exe", "general error c101008d: Failed to write the updated "
                      "manifest to the resource of file \"" +
                          fullPath(R.File) + "\". " + Why);
  };
  auto LastError = [] {
    DWORD Code = ::GetLastError();
    return windowsText(Code == ERROR_BAD_EXE_FORMAT ? ERROR_FILE_CORRUPT
                                                    : Code);
  };
  SmallVector<wchar_t, 128> Path;
  if (std::error_code EC = sys::windows::widenPath(R.File, Path))
    Fail(EC.message());
  HANDLE Update =
      ::BeginUpdateResourceW(Path.data(), /*bDeleteExistingResources=*/FALSE);
  if (!Update)
    Fail(LastError());
  if (!::UpdateResourceW(Update, MAKEINTRESOURCEW(/*RT_MANIFEST*/ 24),
                         MAKEINTRESOURCEW(R.ID),
                         MAKELANGID(LANG_ENGLISH, SUBLANG_ENGLISH_US),
                         const_cast<char *>(Manifest.getBufferStart()),
                         Manifest.getBufferSize())) {
    std::string Why = LastError();
    ::EndUpdateResourceW(Update, /*fDiscard=*/TRUE);
    Fail(Why);
  }
  if (!::EndUpdateResourceW(Update, /*fDiscard=*/FALSE))
    Fail(LastError());
#else
  reportError("the resources of '" + R.File +
              "' can only be written on a Windows host");
#endif
}

/// The attributes of <assemblyIdentity> for the string of /identity, in the
/// order mt.exe writes them.
static std::vector<std::pair<std::string, std::string>>
parseIdentity(StringRef Text) {
  auto Fail = [&](const Twine &Why) {
    mtError("mt.exe", "general error c101008e: Failed to create the manifest "
                      "from the identity string: \"" +
                          Text + "\". " + Why);
  };
  const char *const Malformed =
      "The identity string is malformed. This may be due to a trailing comma, "
      "more than two unnamed attributes, missing attribute name or missing "
      "attribute value.";
  const char *const NotValid = "The manifest contains an attribute for the "
                               "assembly identity which is not valid.";
  // name, and after another name without a key it is the name of a type.
  StringRef Keys[] = {"name",    "TypeName",       "culture",
                      "type",    "version",        "publicKeyToken",
                      "processorArchitecture"};
  std::optional<std::string> Values[std::size(Keys)];

  SmallVector<StringRef, 8> Parts;
  char Quote = 0;
  size_t Begin = 0;
  for (size_t I = 0; I != Text.size(); ++I) {
    if (Quote) {
      if (Text[I] == Quote)
        Quote = 0;
    } else if (Text[I] == '"' || Text[I] == '\'') {
      Quote = Text[I];
    } else if (Text[I] == ',') {
      Parts.push_back(Text.slice(Begin, I));
      Begin = I + 1;
    }
  }
  Parts.push_back(Text.substr(Begin));

  bool SawKey = false;
  for (size_t I = 0; I != Parts.size(); ++I) {
    StringRef Part = Parts[I].trim();
    StringRef Key = Part.split('=').first.rtrim();
    StringRef Value = Part.split('=').second.ltrim();
    bool HasKey = Part.contains('=');
    if (I == 0 && (Part.empty() || HasKey))
      Fail("The parameter is incorrect.");
    if (!HasKey) {
      if (Part.empty() || SawKey || I > 1)
        Fail(Malformed);
      if (I == 1)
        Values[1] = std::move(Values[0]);
      Values[0] = Part.str();
      continue;
    }
    SawKey = true;
    if (Value.size() >= 2 && (Value[0] == '"' || Value[0] == '\'') &&
        Value.back() == Value[0])
      Value = Value.drop_front().drop_back();
    if (Key.empty() || Value.empty())
      Fail(Malformed);
    if (Key.equals_insensitive("language"))
      Key = "culture";
    const auto *Known = llvm::find_if(
        Keys, [&](StringRef K) { return K.equals_insensitive(Key); });
    if (Known == std::end(Keys) || *Known == "TypeName")
      Fail(NotValid);
    std::optional<std::string> &Slot = Values[Known - std::begin(Keys)];
    if (Slot)
      Fail("An identity contains two definitions for the same attribute.");
    Slot = Value.str();
    // A value that means none is not written.
    if (*Known == "culture") {
      if (Value == "*" || Value.equals_insensitive("neutral"))
        Slot = "";
    } else if (*Known == "type") {
      if (Value == "*")
        Fail(NotValid);
    } else if (*Known == "version") {
      SmallVector<StringRef, 4> Numbers;
      Value.split(Numbers, '.');
      if (Numbers.size() > 4)
        Fail(NotValid);
      Slot = "";
      for (size_t N = 0; N != 4; ++N) {
        unsigned Number = 0;
        if (N < Numbers.size() &&
            (Numbers[N].getAsInteger(10, Number) || Number > 0xffff))
          Fail(NotValid);
        *Slot += (N ? "." : "") + std::to_string(Number);
      }
    } else if (*Known == "publicKeyToken") {
      if (Value.equals_insensitive("null"))
        Slot = "";
      else if (Value.size() != 16 || !llvm::all_of(Value, isHexDigit))
        Fail(NotValid);
      else
        Slot = Value.lower();
    } else if (*Known == "processorArchitecture") {
      Slot = Value.lower();
      if (Value == "*" || *Slot == "neutral")
        Slot = "";
      else if (!is_contained({"x86", "amd64", "ia64", "msil", "wow64", "arm",
                              "arm64"},
                             StringRef(*Slot)))
        Fail(NotValid);
    }
  }

  std::vector<std::pair<std::string, std::string>> Attributes;
  for (size_t I = 0; I != std::size(Keys); ++I)
    if (Values[I] && !Values[I]->empty())
      Attributes.emplace_back(Keys[I].str(), *Values[I]);
  return Attributes;
}

/// An error of merging what \p Where names.
static void checkMerge(Error E, const std::string &Where) {
  handleAllErrors(
      std::move(E),
      [&](const windows_manifest::WindowsManifestAttributeError &EI) {
        if (EI.isMissing())
          mtError(Where, "manifest authoring error c1010037: Attribute \"" +
                             EI.getAttribute() +
                             "\" is missing in the manifest snippet.");
        mtError(Where, "manifest authoring error c1010001: Values of "
                       "attribute \"" +
                           EI.getAttribute() +
                           "\" not equal in different manifest snippets.");
      },
      [&](const windows_manifest::WindowsManifestParseError &) {
        mtError(Where, "general error c1010070: Failed to load and parse the "
                       "manifest. Windows was unable to parse the requested "
                       "XML data.");
      },
      [&](const ErrorInfoBase &EI) {
        reportError(Twine(Where) + ": " + EI.message());
      });
}

/// The SHA-1 of a file that <file> names.
static ErrorOr<std::array<uint8_t, 20>> hashFile(StringRef Path) {
  ErrorOr<std::unique_ptr<MemoryBuffer>> Buffer =
      MemoryBuffer::getFile(Path, /*IsText=*/false,
                            /*RequiresNullTerminator=*/false);
  if (!Buffer)
    return Buffer.getError();
  return SHA1::hash(arrayRefFromStringRef((*Buffer)->getBuffer()));
}

int llvm_mt_main(int Argc, char **Argv, const llvm::ToolContext &) {
  CvtResOptTable T;
  unsigned MAI, MAC;
  SmallVector<const char *, 32> ArgsArr(Argv + 1, Argv + Argc);
  BumpPtrAllocator Alloc;
  StringSaver Saver(Alloc);
  cl::ExpandResponseFiles(Saver, cl::TokenizeWindowsCommandLine, ArgsArr);
  // (One that cannot be read stays.)
  for (StringRef Arg : ArgsArr)
    if (Arg.starts_with("@"))
      mtError("mt", "general error c1010096: Failed to process the response "
                    "files. " +
                        systemText(std::make_error_code(
                                       std::errc::no_such_file_or_directory),
                                   Arg.drop_front()));
  opt::InputArgList InputArgs = T.ParseArgs(ArgsArr, MAI, MAC);

  // The options by themselves, from left to right. /manifest takes every file
  // name up to the next option.
  std::vector<std::string> InputFiles;
  std::optional<ManifestResource> InputResource, OutputResource;
  bool InManifestList = false;
  for (const opt::Arg *Arg : InputArgs) {
    unsigned ID = Arg->getOption().getID();
    if (ID == OPT_INPUT || ID == OPT_UNKNOWN) {
      std::string Name = Arg->getAsString(InputArgs);
      // (A path of a host where they start with a slash.)
      if (ID == OPT_INPUT && InManifestList &&
          (!StringRef(Name).starts_with("/") || sys::fs::exists(Name))) {
        InputFiles.push_back(Name);
        continue;
      }
      usageError("c1010007",
                 "Unexpected/Unknown option \"" + Twine(Name) + "\".");
    }
    InManifestList = ID == OPT_manifest;
    switch (ID) {
    case OPT_help:
      T.printHelp(outs(), "llvm-mt [options]", "Manifest Tool", false);
      return 0;
    case OPT_identity_bare:
    case OPT_rgs_bare:
    case OPT_tlb_bare:
    case OPT_winmd_bare:
    case OPT_dll_bare:
    case OPT_replacements_bare:
    case OPT_managed_assembly_name_bare:
    case OPT_out_bare:
    case OPT_input_resource_bare:
    case OPT_output_resource_bare:
    case OPT_update_resource_bare:
      missingOption(Arg->getSpelling());
    case OPT_identity:
    case OPT_rgs:
    case OPT_tlb:
    case OPT_winmd:
    case OPT_dll:
    case OPT_replacements:
    case OPT_managed_assembly_name:
    case OPT_out:
    case OPT_input_resource:
    case OPT_output_resource:
    case OPT_update_resource:
    case OPT_hash_update:
    case OPT_validate_file_hashes:
      if (!*Arg->getValue())
        missingOption(Arg->getSpelling());
      break;
    default:
      break;
    }
    if (ID == OPT_input_resource || ID == OPT_update_resource)
      InputResource = parseResource(Arg->getValue());
    if (ID == OPT_output_resource || ID == OPT_update_resource)
      OutputResource = parseResource(Arg->getValue());
  }
  if (InManifestList && InputFiles.empty())
    mtError("mt.exe", "command line error c101000b: No manifests specified "
                      "after the manifest option.");

  // The options together.
  bool MakesFromDLL = InputArgs.hasArg(OPT_rgs, OPT_tlb, OPT_winmd);
  if (InputArgs.hasArg(OPT_dll)) {
    if (!MakesFromDLL)
      usageError("c10100aa",
                 "Invalid command-line usage - some incorrect options / "
                 "combination of options specified.");
  } else if (MakesFromDLL || InputArgs.hasArg(OPT_replacements)) {
    missingOption("dll");
  }
  bool IsManaged = InputArgs.hasArg(OPT_managed_assembly_name);
  if (!IsManaged && InputArgs.hasArg(OPT_no_dependency, OPT_category))
    missingOption("managedassemblyname");

  const bool HasIdentity = InputArgs.hasArg(OPT_identity);
  const bool HasInput = !InputFiles.empty() || InputResource;
  const bool HasOutput = InputArgs.hasArg(OPT_out) || OutputResource;
  if (!HasInput && !HasIdentity && !MakesFromDLL && !IsManaged)
    usageError("c10100a7",
               "No manifest inputs were specified / generated that are needed "
               "by the options specified on the command line.");
  if (!HasOutput && (InputFiles.size() > 1 || !HasInput))
    usageError("c10100a8", "No manifest outputs were specified to store the "
                           "final manifest.");
  const bool UpdateHashes =
      InputArgs.hasArg(OPT_hash_update, OPT_hash_update_bare);
  const bool ValidateHashes =
      InputArgs.hasArg(OPT_validate_file_hashes, OPT_validate_file_hashes_bare);
  if (!HasOutput && !HasIdentity && !MakesFromDLL && !IsManaged &&
      !UpdateHashes && !ValidateHashes &&
      !InputArgs.hasArg(OPT_validate_manifest, OPT_canonicalize,
                        OPT_check_for_duplicates, OPT_make_cdfs))
    usageError("c10100a9",
               "Some operation on the input manifests must be specified (even "
               "if it is just to pipe the input to the output).");

  // MT-GENERATE: what mt.exe generates a manifest from and this tool cannot
  // read is never ignored: the program would run without its registration.
  const std::pair<unsigned, const char *> Sources[] = {
      {OPT_rgs, "rgs"}, {OPT_tlb, "tlb"}, {OPT_winmd, "winmd"}};
  for (const auto &[ID, Name] : Sources) {
    if (!InputArgs.hasArg(ID))
      continue;
    if (!sys::fs::exists(InputArgs.getLastArgValue(ID))) {
      outs() << "Unable to process the ." << Name << " file\r\n";
      outs().flush();
      return ErrorExitCode;
    }
    reportError(Twine("/") + Name +
                " is not supported: this tool cannot generate a manifest from "
                "a ." +
                Name + " file");
  }
  if (IsManaged) {
    StringRef File = InputArgs.getLastArgValue(OPT_managed_assembly_name);
    if (!sys::fs::exists(File)) {
      outs() << "\r\nmt.exe : genman error Gc1010032: Failed to open scope on "
                "file \""
             << fullPath(File) << "\".\r\r\n";
      mtError(File, "general error c1010081: Failed to generate a manifest "
                    "from the managed assembly. The system cannot find the "
                    "file specified.");
    }
    reportError("/managedassemblyname is not supported: this tool cannot "
                "generate a manifest from a managed assembly");
  }

  // Where the result goes. Only /hashupdate changes the only manifest in
  // place; the other operations without an output just look at it.
  StringRef OutputFile = InputArgs.getLastArgValue(OPT_out);
  if (!HasOutput && UpdateHashes && InputFiles.size() == 1 && !InputResource)
    OutputFile = InputFiles[0];
  // The manifest that messages, a .cdf file and relative paths belong to.
  StringRef ResultFile = OutputFile;
  if (!HasOutput && InputFiles.size() == 1)
    ResultFile = InputFiles[0];

  windows_manifest::WindowsManifestMerger Merger;

  // The manifest of the image comes first, as in mt.exe.
  if (InputResource) {
    std::string Why;
    std::unique_ptr<MemoryBuffer> ImageManifest =
        readResource(*InputResource, Why);
    if (!ImageManifest)
      mtError("mt.exe", "general error c101008c: Failed to read the manifest "
                        "from the resource of file \"" +
                            fullPath(InputResource->File) + "\". " + Why);
    checkMerge(Merger.merge(*ImageManifest), "mt.exe");
  }

  for (const auto &File : InputFiles) {
    ErrorOr<std::unique_ptr<MemoryBuffer>> ManifestOrErr =
        MemoryBuffer::getFile(File);
    if (!ManifestOrErr)
      mtError(fullPath(File),
              "general error c1010070: Failed to load and parse the "
              "manifest. " +
                  systemText(ManifestOrErr.getError(), File));
    checkMerge(Merger.merge(*ManifestOrErr.get()), fullPath(File));
  }

  if (HasIdentity)
    checkMerge(Merger.mergeIdentity(
                   parseIdentity(InputArgs.getLastArgValue(OPT_identity))),
               "mt.exe");

  // The files that <file> names are in the directory that the option gives, or
  // where the manifest is; with an image as the only output mt.exe has none.
  auto FileIn = [&](unsigned ID, StringRef Name) {
    SmallString<256> Path(InputArgs.hasArg(ID)
                              ? InputArgs.getLastArgValue(ID)
                              : sys::path::parent_path(ResultFile));
    sys::path::append(Path, Name);
    return Path;
  };

  if (UpdateHashes) {
    std::vector<windows_manifest::ManifestFile> Files = Merger.getFiles();
    for (size_t I = 0; I != Files.size(); ++I) {
      if (!Files[I].Name || Files[I].Name->empty())
        mtError("mt.exe",
                "general error c1010085: Failed to update the hashes of the "
                "manifest \"" +
                    (ResultFile.empty() ? "(null)" : fullPath(ResultFile)) +
                    "\". The manifest file contains one or more syntax "
                    "errors.");
      SmallString<256> Path = FileIn(OPT_hash_update, *Files[I].Name);
      ErrorOr<std::array<uint8_t, 20>> Hash = std::make_error_code(
          std::errc::no_such_file_or_directory);
      if (InputArgs.hasArg(OPT_hash_update) || !ResultFile.empty())
        Hash = hashFile(Path);
      if (!Hash)
        mtError("mt.exe", "general error c1010090: Failed to hash file \"" +
                              Twine(*Files[I].Name) + "\". " +
                              systemText(Hash.getError(), Path));
      Merger.setFileHash(I, toHex(*Hash, /*LowerCase=*/true),
                         encodeBase64(*Hash));
    }
  }
  if (InputArgs.hasArg(OPT_canonicalize))
    Merger.sortAttributes();

  const std::vector<windows_manifest::ManifestFile> Files = Merger.getFiles();
  if (InputArgs.hasArg(OPT_check_for_duplicates)) {
    StringSet<> Seen;
    for (const windows_manifest::ManifestFile &F : Files)
      if (F.Name && !Seen.insert(StringRef(*F.Name).lower()).second)
        mtError("mt.exe",
                "manifest authoring error c1010093: Resultant manifest (" +
                    (ResultFile.empty() ? "(null)" : fullPath(ResultFile)) +
                    ") contains duplicate <file> elements.");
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
      std::string Why;
      std::unique_ptr<MemoryBuffer> Old = readResource(*OutputResource, Why);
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
  if (!OutputFile.empty()) {
    auto Check = [&](Error E) {
      if (E)
        reportError(Twine(OutputFile) + ": " +
                    errorToErrorCode(std::move(E)).message());
    };
    Expected<std::unique_ptr<FileOutputBuffer>> FileOrErr =
        FileOutputBuffer::create(OutputFile, OutputBuffer->getBufferSize());
    if (!FileOrErr)
      Check(FileOrErr.takeError());
    std::unique_ptr<FileOutputBuffer> FileBuffer = std::move(*FileOrErr);
    std::copy(OutputBuffer->getBufferStart(), OutputBuffer->getBufferEnd(),
              FileBuffer->getBufferStart());
    Check(FileBuffer->commit());
  }

  if (InputArgs.hasArg(OPT_make_cdfs)) {
    if (ResultFile.empty()) {
      outs().flush();
      WithColor::warning(errs(), "llvm-mt")
          << "/makecdfs: no manifest file, no .cdf file is written\n";
    } else {
      std::string CDF = (ResultFile + ".cdf").str();
      StringRef Name = sys::path::filename(ResultFile);
      std::error_code EC;
      raw_fd_ostream OS(CDF, EC, sys::fs::OF_None);
      if (EC)
        reportError(Twine(CDF) + ": " + EC.message());
      OS << "[CatalogHeader]\r\nName=" << sys::path::stem(Name)
         << ".cat\r\nResultDir=" << sys::path::parent_path(fullPath(ResultFile))
         << "\r\n\r\n[CatalogFiles]\r\n<HASH>" << Name << '=' << Name << "\r\n"
         << Name << '=' << Name << "\r\n";
    }
  }

  if (ValidateHashes) {
    const std::string Where =
        ResultFile.empty() ? "mt.exe" : fullPath(ResultFile);
    for (const windows_manifest::ManifestFile &F : Files) {
      if (!F.Name || F.Name->empty())
        mtError("mt.exe", "general error c1010086: Failed to validate the "
                          "hashes of the manifest. The manifest file contains "
                          "one or more syntax errors.");
      if (F.HashAlgorithm && *F.HashAlgorithm != "SHA1")
        mtError(Where, "manifest authoring error c101006c: Unknown Hash "
                       "Algorithm: \"" +
                           Twine(*F.HashAlgorithm) + "\" in <file name=\"" +
                           *F.Name + "\" .../>.");
      ErrorOr<std::array<uint8_t, 20>> Hash =
          hashFile(FileIn(OPT_validate_file_hashes, *F.Name));
      // (The digits of the attribute are lower case.)
      if (!Hash || !F.Hash || *F.Hash != toHex(*Hash, /*LowerCase=*/true))
        mtError(Where, "general error c1010060: Hash validation failed for "
                       "<file> element with name=\"" +
                           Twine(*F.Name) + "\".");
    }
    outs() << "All hashes of <file> elements verified to be valid.\r\r\n";
  }
  if (InputArgs.hasArg(OPT_validate_manifest))
    outs() << "Parsing of manifest successful.\r\r\n";
  return ExitCode;
}
