//===- Config.h -------------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLD_COFF_CONFIG_H
#define LLD_COFF_CONFIG_H

#include "lld/Common/ErrorHandler.h"
#include "llvm/ADT/MapVector.h"
#include "llvm/ADT/SetVector.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/ADT/StringSet.h"
#include "llvm/Object/COFF.h"
#include "llvm/Object/COFFImportFile.h"
#include "llvm/Support/CachePruning.h"
#include "llvm/Support/VirtualFileSystem.h"
#include <cstdint>
#include <map>
#include <string>

namespace lld::coff {

using llvm::COFF::IMAGE_FILE_MACHINE_UNKNOWN;
using llvm::COFF::WindowsSubsystem;
using llvm::StringRef;
class COFFLinkerContext;
class DefinedAbsolute;
class StringChunk;
class Symbol;
class InputFile;
class SectionChunk;

// Short aliases.
static const auto AMD64 = llvm::COFF::IMAGE_FILE_MACHINE_AMD64;
static const auto ARM64 = llvm::COFF::IMAGE_FILE_MACHINE_ARM64;
static const auto ARM64EC = llvm::COFF::IMAGE_FILE_MACHINE_ARM64EC;
static const auto ARM64X = llvm::COFF::IMAGE_FILE_MACHINE_ARM64X;
static const auto ARMNT = llvm::COFF::IMAGE_FILE_MACHINE_ARMNT;
static const auto I386 = llvm::COFF::IMAGE_FILE_MACHINE_I386;

enum class ExportSource {
  Unset,
  Directives,
  Export,
  ModuleDefinition,
  ExportAll,
};

enum class EmitKind { Obj, LLVM, ASM };

// Represents an /export option.
struct Export {
  StringRef name;       // N in /export:N or /export:E=N
  StringRef extName;    // E in /export:E=N
  StringRef exportAs;   // E in /export:N,EXPORTAS,E
  StringRef importName; // GNU specific: N in "othername == N"
  Symbol *sym = nullptr;
  uint16_t ordinal = 0;
  bool explicitOrdinal = false; // set by assignExportOrdinals
  bool noname = false;
  bool data = false;
  bool isPrivate = false;
  bool constant = false;

  // If an export is a form of /export:foo=dllname.bar, that means
  // that foo should be exported as an alias to bar in the DLL.
  // forwardTo is set to "dllname.bar" part. Usually empty.
  StringRef forwardTo;
  StringChunk *forwardChunk = nullptr;

  ExportSource source = ExportSource::Unset;
  StringRef symbolName;
  StringRef exportName; // Name in DLL
  // The name an EXPORTAS export is laid out and numbered by in the .exp (its
  // own name; link.exe 14.51, probed); set by fixupExports.
  StringRef layoutName;
  // The order link.exe meets the export in (/DEF, then /EXPORT, then the
  // directives); it numbers the import library's members.
  uint32_t libSlot = 0;
  // The object whose directive this is (a file name, as link.exe names it).
  StringRef origin;

  bool operator==(const Export &e) const {
    return (name == e.name && extName == e.extName && exportAs == e.exportAs &&
            importName == e.importName && ordinal == e.ordinal &&
            noname == e.noname && data == e.data && isPrivate == e.isPrivate);
  }
};

enum class DebugType {
  None  = 0x0,
  CV    = 0x1,  /// CodeView
  PData = 0x2,  /// Procedure Data
  Fixup = 0x4,  /// Relocation Table
};

// The state /guard options add up to (link.exe 14.51, measured): each is an
// independent bit, and the image is guarded when any is set.
enum GuardCFLevel {
  Off     = 0x0,
  CF      = 0x1, /// Emit gfids tables
  LongJmp = 0x2, /// Emit longjmp tables
  EHCont  = 0x4, /// Emit ehcont tables
  ExportInfo     = 0x8,  /// Mark functions that are only exported in the table
  ExportSuppress = 0x10, /// Enable export suppression (not in a DLL)
  GuardSupported = 0x1f,
  // Names link.exe knows whose effect lld-link does not have.
  GuardXFG              = 0x20,
  GuardCFW              = 0x40,
  GuardRetpoline        = 0x80,
  GuardMixed            = 0x100,
  GuardDelayLoadSignRet = 0x200
};

enum class ICFLevel {
  None,
  Safe, // Safe ICF for all sections.
  All,  // Aggressive ICF for code, but safe ICF for data, similar to MSVC's
        // behavior.
};

enum class BuildIDHash {
  None,
  PDB,
  Binary,
};

// Global configuration.
struct Configuration {
  enum ManifestKind { Default, SideBySide, Embed, No };
  bool is64() const { return llvm::COFF::is64Bit(machine); }

  std::unique_ptr<MemoryBuffer> dosStub;
  llvm::COFF::MachineTypes machine = IMAGE_FILE_MACHINE_UNKNOWN;
  bool machineInferred = false;
  size_t wordsize;
  bool verbose = false;
  bool verboseLib = false; // /verbose:lib
  WindowsSubsystem subsystem = llvm::COFF::IMAGE_SUBSYSTEM_UNKNOWN;
  bool noEntry = false;
  std::string outputFile;
  std::string importName;
  // Without /OUT, the image name made from the first object given: the import
  // library, the .exp and the PDB are named by it also when /DEF's LIBRARY or
  // NAME names the image itself (link.exe 14.51, probed).
  std::string defaultOutputFile;
  bool importNameIsDll = false; // importName is of a LIBRARY, not a NAME
  bool demangle = true;
  bool doGC = true;
  ICFLevel doICF = ICFLevel::None;
  bool tailMerge;
  bool relocatable = true;
  bool forceMultiple = false;
  bool forceMultipleRes = false;
  bool forceUnresolved = false;
  bool debug = false;
  bool includeDwarfChunks = false;
  bool debugGHashes = false;
  bool writeSymtab = false;
  bool driver = false;
  bool driverUponly = false;
  bool driverWdm = false;
  bool showTiming = false;
  bool showSummary = false;
  bool printSearchPaths = false;
  unsigned debugTypes = static_cast<unsigned>(DebugType::None);
  llvm::SmallVector<llvm::StringRef, 0> mllvmOpts;
  std::vector<std::string> natvisFiles;
  llvm::StringMap<std::string> namedStreams;
  std::vector<llvm::StringRef> sourceLinkFiles; // contents, /SOURCELINK
  llvm::SmallString<128> pdbAltPath;
  int pdbPageSize = 4096;
  llvm::SmallString<128> pdbPath;
  llvm::SmallString<128> pdbSourcePath;
  // openrt: /pathmap:<from>=<to>, path prefixes replaced in the PDB
  // (mapPathPrefix).
  std::vector<std::pair<std::string, std::string>> pdbPathMap;
  std::vector<llvm::StringRef> argv;

  // Symbols in this set are considered as live by the garbage collector.
  std::vector<Symbol *> gcroot;

  llvm::StringSet<> noDefaultLibs;
  bool noDefaultLibAll = false;

  // True if we are creating a DLL.
  bool dll = false;
  StringRef implib;
  bool noimplib = false;
  bool noexp = false; // /NOEXP: no .exp beside the import library
  StringRef defFile;  // /DEF:<path>, for the .exp's file checksum
  std::string defDirectives; // the .exp's .drectve from the .def (F224)
  llvm::StringSet<> delayLoads;
  bool delayUnload = false; // /delay:unload: emit UnloadDelayImportTable.
  bool delayNoBind = false; // /delay:nobind: no-op, lld never emits a BIAT.
  std::map<std::string, int> dllOrder;
  Symbol *arm64ECIcallHelper = nullptr;

  llvm::DenseSet<llvm::StringRef> saveTempsArgs;

  // /guard
  unsigned guardCF = GuardCFLevel::Off;
  bool forceGuardEHCont = false; // /force:guardehcont

  // Used for SafeSEH.
  bool safeSEH = false;
  // /SAFESEH given (last of /SAFESEH and /SAFESEH:NO): an object with code and
  // without the SafeSEH bit is an error. Otherwise (the default) such an
  // object makes the image a non-SafeSEH one, as with link.exe.
  bool safeSEHExplicit = false;
  Symbol *sehTable = nullptr;
  Symbol *sehCount = nullptr;
  bool noSEH = false;

  // Used for /opt:lldlto=N
  unsigned ltoo = 2;
  // Used for /opt:lldltocgo=N
  std::optional<unsigned> ltoCgo;

  // Used for /opt:lldltojobs=N
  std::string thinLTOJobs;
  // Used for /opt:lldltopartitions=N
  unsigned ltoPartitions = 1;

  // Used for /lldltocache=path
  StringRef ltoCache;
  // Used for /lldltocachepolicy=policy
  llvm::CachePruningPolicy ltoCachePolicy;

  // Used for /thinlto-distributor:<path>
  StringRef dtltoDistributor;

  // Used for /thinlto-distributor-arg:<arg>
  llvm::SmallVector<llvm::StringRef, 0> dtltoDistributorArgs;

  // Used for /thinlto-remote-compiler:<path>
  StringRef dtltoCompiler;

  // Used for /thinlto-remote-compiler-prepend-arg:<arg>
  llvm::SmallVector<llvm::StringRef, 0> dtltoCompilerPrependArgs;

  // Used for /thinlto-remote-compiler-arg:<arg>
  llvm::SmallVector<llvm::StringRef, 0> dtltoCompilerArgs;

  // Used for /fat-lto-objects
  bool fatLTOObjects = false;

  // Used for /opt:[no]ltodebugpassmanager
  bool ltoDebugPassManager = false;

  // Used for /merge:from=to (e.g. /merge:.rdata=.text)
  std::map<StringRef, StringRef> merge;

  // Used for /discard-section:.name
  llvm::StringSet<> discardSection;

  // Used for /section=.name,{DEKPRSW} to set section attributes.
  std::map<StringRef, uint32_t> section;
  // Used for /sectionlayout: to layout sections in specified order.
  std::map<std::string, int> sectionOrder;

  // Options for manifest files.
  ManifestKind manifest = Default;
  int manifestID = 1;
  llvm::SetVector<StringRef> manifestDependencies;
  bool manifestUAC = true;
  std::vector<std::string> manifestInput;
  // The attributes of <requestedExecutionLevel>, verbatim from /MANIFESTUAC.
  StringRef manifestUACText = "level='asInvoker' uiAccess='false'";
  StringRef manifestFile;

  // used for /arm64xsameaddress
  std::vector<std::pair<Symbol *, Symbol *>> sameAddresses;

  // used for /dwodir
  StringRef dwoDir;

  // Used for /failifmismatch.
  std::map<StringRef, std::pair<StringRef, InputFile *>> mustMatch;

  // Used for /order.
  llvm::StringMap<int> order;

  // Used for /lldmap.
  std::string lldmapFile;

  // Used for /map.
  std::string mapFile;

  // Used for /mapinfo.
  bool mapInfo = false;

  // Used for /thinlto-index-only:
  llvm::StringRef thinLTOIndexOnlyArg;

  // Used for /thinlto-prefix-replace:
  // Replace the prefix in paths generated for ThinLTO, replacing
  // thinLTOPrefixReplaceOld with thinLTOPrefixReplaceNew. If
  // thinLTOPrefixReplaceNativeObject is defined, replace the prefix of object
  // file paths written to the response file given in the
  // --thinlto-index-only=${response} option with
  // thinLTOPrefixReplaceNativeObject, instead of thinLTOPrefixReplaceNew.
  llvm::StringRef thinLTOPrefixReplaceOld;
  llvm::StringRef thinLTOPrefixReplaceNew;
  llvm::StringRef thinLTOPrefixReplaceNativeObject;

  // Used for /thinlto-object-suffix-replace:
  std::pair<llvm::StringRef, llvm::StringRef> thinLTOObjectSuffixReplace;

  // Used for /lto-obj-path:
  llvm::StringRef ltoObjPath;

  // Used for /lto-cs-profile-generate:
  bool ltoCSProfileGenerate = false;

  // Used for /lto-cs-profile-path
  llvm::StringRef ltoCSProfileFile;

  // Used for /lto-pgo-warn-mismatch:
  bool ltoPGOWarnMismatch = true;

  // Used for /lto-sample-profile:
  llvm::StringRef ltoSampleProfileName;

  // Used for /call-graph-ordering-file:
  llvm::MapVector<std::pair<const SectionChunk *, const SectionChunk *>,
                  uint64_t>
      callGraphProfile;
  bool callGraphProfileSort = false;

  // Used for /print-symbol-order:
  StringRef printSymbolOrder;

  // Used for /vfsoverlay:
  std::unique_ptr<llvm::vfs::FileSystem> vfs;

  uint64_t align = 4096;
  uint64_t imageBase = -1;
  uint64_t fileAlign = 512;
  uint64_t stackReserve = 1024 * 1024;
  uint64_t stackCommit = 4096;
  uint64_t heapReserve = 1024 * 1024;
  uint64_t heapCommit = 4096;
  uint32_t majorImageVersion = 0;
  uint32_t minorImageVersion = 0;
  // If changing the default os/subsys version here, update the default in
  // the MinGW driver accordingly.
  uint32_t majorOSVersion = 6;
  uint32_t minorOSVersion = 0;
  uint32_t majorSubsystemVersion = 6;
  uint32_t minorSubsystemVersion = 0;
  uint32_t timestamp = 0;
  uint32_t functionPadMin = 0;
  uint32_t timeTraceGranularity = 0;
  uint16_t dependentLoadFlags = 0;
  bool dynamicBase = true;
  bool allowBind = true;
  bool cetCompat = false;
  bool cetCompatStrict = false;
  bool cetCompatIpValidationRelaxed = false;
  bool cetCompatDynamicApisInProcOnly = false;
  bool hotpatchCompat = false;
  bool nxCompat = true;
  bool allowIsolation = true;
  bool terminalServerAware = true;
  bool largeAddressAware = false;
  bool highEntropyVA = false;
  bool appContainer = false;
  bool mergeDebugDirectory = true;
  bool mingw = false;
  bool warnMissingOrderSymbol = true;
  bool warnUnorderable = true; // LNK4065
  bool warnLocallyDefinedImported = true;
  bool warnDebugInfoUnusable = true;
  bool warnLongSectionNames = true;
  bool warnStdcallFixup = true;
  bool warnImportedDllMain = true;
  bool warnAsanNoDebug = true; // LNK4302; /ignore:4302 turns it off
  bool warnAsanIncremental = true; // LNK4300; /ignore:4300 turns it off
  // /WX, /WX:NO, /WX:nnnn[,nnnn] as link.exe 14.51: the last of them sets the
  // mode; the numbers of every /WX:nnnn add up (/WX:NO does not clear them).
  enum class WarnAsError { Off, All, Listed } warnAsError = WarnAsError::Off;
  llvm::SmallVector<unsigned, 4> warnAsErrorCodes;
  bool isWarnAsError(unsigned code) const {
    return warnAsError == WarnAsError::All ||
           (warnAsError == WarnAsError::Listed &&
            llvm::is_contained(warnAsErrorCodes, code));
  }
  // /IGNORE:nnnn[,nnnn] (link.exe 14.51, probed): the warning is not printed
  // and /WX does not see it. LNK4017, LNK4044 and LNK4088 cannot be
  // ignored.
  llvm::SmallVector<unsigned, 4> ignoredWarnings;
  bool isIgnoredWarning(unsigned code) const {
    return code != 4017 && code != 4044 && code != 4088 &&
           llvm::is_contained(ignoredWarnings, code);
  }
  // The option warnings (LNK4044, LNK4315, LNK4075) as printed, in order:
  // link.exe prints them again when it restarts a link (see LNK4300).
  bool recordOptionWarnings = true;
  std::vector<std::pair<unsigned, std::string>> optionWarnings;
  // /INCLUDE and /ENTRY symbols, in order: link.exe lists them first among
  // unresolved symbols (SymbolTable::reportProblemSymbols).
  std::vector<Symbol *> earlyRoots;
  // The .exp file as "Creating library" named it: the origin of an
  // unresolved export in a link without object files.
  std::string expFileShown;
  // The file /DEF's LIBRARY or NAME names when /OUT names another one: the
  // directive is ignored (LNK4070 after the .exp is written).
  std::string defOutIgnored;
  // LNK2005 errors so far: after symbol resolution LNK1169 ends the link.
  uint64_t duplicateErrors = 0;
  // /FORCE kept a duplicate (LNK4006); LNK4088 was printed.
  bool forcedDuplicate = false;
  bool forceWarningShown = false;
  // LOGO-OPENRT: the logo was printed (no /nologo, --version or /lldmingw);
  // a restart prints it again.
  bool logo = false;
  bool incremental = true;
  bool integrityCheck = false;
  bool killAt = false;
  bool repro = false;

  // /dynamicdeopt: dynamicDeoptLink in the second link (of the .alt twins);
  // dynamicDeoptArgv is the command line of the first, for the second.
  bool dynamicDeopt = false;
  bool dynamicDeoptLink = false;
  std::vector<std::string> dynamicDeoptArgv;
  std::string dynamicDeoptSuffix = ".alt"; // /dynamicdeopt:suffix=<x>
  bool enclave = false;                    // /ENCLAVE
  bool odr = false;                        // /ODR (with a PDB)
  bool allowBadRvaForFirstSection = false; // first section at RVA 0
  std::string pdbStrippedPath;             // /PDBSTRIPPED; empty: none
  bool swaprunCD = false;
  bool swaprunNet = false;
  bool thinLTOEmitImportsFiles;
  bool thinLTOIndexOnly;
  bool timeTraceEnabled = false;
  bool autoImport = false;
  bool pseudoRelocs = false;
  bool stdcallFixup = false;
  bool writeCheckSum = false;
  bool prefetchInputs = false;
  EmitKind emit = EmitKind::Obj;
  bool allowDuplicateWeak = false;
  BuildIDHash buildIDHash = BuildIDHash::None;
};

struct COFFSyncStream : SyncStream {
  COFFLinkerContext &ctx;
  COFFSyncStream(COFFLinkerContext &ctx, DiagLevel level);
};

template <typename T>
std::enable_if_t<!std::is_pointer_v<std::remove_reference_t<T>>,
                 const COFFSyncStream &>
operator<<(const COFFSyncStream &s, T &&v) {
  s.os << std::forward<T>(v);
  return s;
}

inline const COFFSyncStream &operator<<(const COFFSyncStream &s,
                                        const char *v) {
  s.os << v;
  return s;
}

inline const COFFSyncStream &operator<<(const COFFSyncStream &s, Error v) {
  s.os << llvm::toString(std::move(v));
  return s;
}

// Report a log if -verbose is specified.
COFFSyncStream Log(COFFLinkerContext &ctx);

// Print a message to stdout.
COFFSyncStream Msg(COFFLinkerContext &ctx);

// Report a warning. Upgraded to an error if /WX is specified.
COFFSyncStream Warn(COFFLinkerContext &ctx);

// Report an error that will suppress the output file generation.
COFFSyncStream Err(COFFLinkerContext &ctx);

// Report a fatal error that exits immediately. This should generally be avoided
// in favor of Err.
COFFSyncStream Fatal(COFFLinkerContext &ctx);

uint64_t errCount(COFFLinkerContext &ctx);

// link.exe 14.51 lines, on the diagnostics stream (stdout, as link.exe; stderr
// in MinGW mode). lnkWarn: "LINK : warning LNKnnnn: text"; under /WX or
// /WX:nnnn it is followed by LNK1218 and exit code nnnn. lnkFatal:
// "LINK : fatal error LNKnnnn: text", exit code nnnn.
void lnkWarn(COFFLinkerContext &ctx, unsigned code, const llvm::Twine &text);
[[noreturn]] void lnkFatal(COFFLinkerContext &ctx, unsigned code,
                           const llvm::Twine &text);
// The same with another origin than "LINK" ("a.obj : warning LNK4042: ...",
// "out.exe : fatal error LNK1120: ..."); lnkErrorAt counts as an error.
void lnkWarnAt(COFFLinkerContext &ctx, llvm::StringRef where, unsigned code,
               const llvm::Twine &text);
void lnkErrorAt(COFFLinkerContext &ctx, llvm::StringRef where, unsigned code,
                const llvm::Twine &text);
[[noreturn]] void lnkFatalAt(COFFLinkerContext &ctx, llvm::StringRef where,
                             unsigned code, const llvm::Twine &text);
// A path as link.exe writes it in a message: as given, with backslashes.
std::string linkPath(llvm::StringRef path);
// A machine type in LNK1112 and LNK4272: "x64", "x86", "ARM64", ...
llvm::StringRef linkMachineName(llvm::COFF::MachineTypes mt);
// LOGO-OPENRT: the logo, two lines and an empty one, on stdout.
void printLogo(COFFLinkerContext &ctx, const char *argv0);
// PDB-PATHMAP: <to> followed by the rest of a path whose prefix /pathmap
// matched. F232: a POSIX root (<to> starts with '/') makes the rest use '/'
// too, so a Windows path does not come out mixed ("/b\lib\x.pdb").
inline std::string mapPathPrefix(llvm::StringRef to, llvm::StringRef rest) {
  std::string s = (to + rest).str();
  if (to.starts_with("/"))
    for (char &c : s)
      if (c == '\\')
        c = '/';
  return s;
}
// LNK1218 and exit with the warning's number when /WX or /WX:nnnn makes
// warning `code` (0: one without a number) an error.
void stopIfWarnAsError(COFFLinkerContext &ctx, unsigned code);

// The link.exe version whose files lld-link writes (the back-end version and
// @comp.id of a .exp or import library object) and the name lld-link gives
// itself there (LOGO-OPENRT naming: never a Microsoft product name). Shared
// with llvm-lib (COFFImportFile.h).
inline constexpr const uint16_t (&linkVersion)[4] =
    llvm::object::OpenRTLinkVersion;
inline constexpr const char *linkIdentity = llvm::object::OpenRTLinkIdentity;

} // namespace lld::coff

#endif
