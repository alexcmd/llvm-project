//===- Driver.h -------------------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLD_COFF_DRIVER_H
#define LLD_COFF_DRIVER_H

#include "Config.h"
#include "SymbolTable.h"
#include "lld/Common/LLVM.h"
#include "lld/Common/Reproduce.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/ADT/StringSet.h"
#include "llvm/Object/Archive.h"
#include "llvm/Object/COFF.h"
#include "llvm/Object/COFFInputCheck.h"
#include "llvm/Option/Arg.h"
#include "llvm/Option/ArgList.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/TarWriter.h"
#include "llvm/WindowsDriver/MSVCPaths.h"
#include <chrono>
#include <memory>
#include <optional>
#include <set>
#include <vector>

namespace lld::coff {

using llvm::COFF::MachineTypes;
using llvm::COFF::WindowsSubsystem;
using std::optional;

class COFFOptTable : public llvm::opt::GenericOptTable {
public:
  COFFOptTable();
};

// The result of parsing the .drective section. The /export: and /include:
// options are handled separately because they reference symbols, and the number
// of symbols can be quite large. The LLVM Option library will perform at least
// one memory allocation per argument, and that is prohibitively slow for
// parsing directives.
struct ParsedDirectives {
  std::vector<StringRef> exports;
  std::vector<StringRef> includes;
  std::vector<StringRef> excludes;
  llvm::opt::InputArgList args;
};

class ArgParser {
public:
  ArgParser(COFFLinkerContext &ctx);

  // Parses command line options.
  llvm::opt::InputArgList parse(llvm::ArrayRef<const char *> args);

  // Tokenizes a given string and then parses as command line options.
  llvm::opt::InputArgList parse(StringRef s) { return parse(tokenize(s)); }

  // Tokenizes a given string and then parses as command line options in
  // .drectve section. /EXPORT options are returned in second element
  // to be processed in fastpath.
  ParsedDirectives parseDirectives(StringRef s);

private:
  // Concatenate LINK environment variable.
  void addLINK(SmallVector<const char *, 256> &argv);

  std::vector<const char *> tokenize(StringRef s);

  COFFLinkerContext &ctx;
};

// link.exe 14.51 messages for a bad option value (DriverUtils.cpp).
std::string optionText(const llvm::opt::Arg *arg);
[[noreturn]] void badOptionNumber(COFFLinkerContext &ctx,
                                  const llvm::opt::Arg *arg);
[[noreturn]] void badOptionSyntax(COFFLinkerContext &ctx,
                                  const llvm::opt::Arg *arg);

class LinkerDriver {
public:
  LinkerDriver(COFFLinkerContext &ctx) : ctx(ctx) {}

  void linkerMain(llvm::ArrayRef<const char *> args);

  void addFile(InputFile *file);

  void addClangLibSearchPaths(const std::string &argv0);

  // Used by ArchiveFile to enqueue members.
  void enqueueArchiveMember(const Archive::Child &c, const Archive::Symbol &sym,
                            StringRef parentName);

  // The libraries of the link in search order; not kept in MinGW mode.
  struct Library {
    std::string path; // as link.exe names it
    const llvm::object::Archive *archive = nullptr;
    bool used = false; // a member of it was loaded
    std::optional<llvm::object::COFFInputError> damage;
  };
  std::vector<std::unique_ptr<Library>> libraries;
  // Names link.exe leaves to a later library only when it is searched: see ArchiveFile::retryRefused.
  llvm::DenseSet<llvm::StringRef> refusedSymbols;
  void librariesSearched(size_t end);
  void warnForeignLibraries(); // LNK4272

  // /VERBOSE: the first object whose undefined symbol has the name.
  InputFile *referencingFile(StringRef name);
  std::unique_ptr<llvm::DenseMap<llvm::StringRef, InputFile *>> verboseRefs;

  void parseSection(StringRef); // /SECTION and SECTIONS of a .def

  // Whether link.exe leaves a library member of this machine type out.
  bool isForeignMachine(MachineTypes mt) const;

  // The file whose reference loads an archive member, for /VERBOSE.
  InputFile *lazyReference = nullptr;

  enum class InputOpt { None, DefaultLib, WholeArchive };
  void enqueuePDB(StringRef Path) { enqueuePath(Path, false); }

  MemoryBufferRef takeBuffer(std::unique_ptr<MemoryBuffer> mb);

  // The name of the image in import libraries and, outside MinGW mode, in the
  // export directory:
  //
  //        | LIBRARY w/ ext |   LIBRARY w/o ext   | no LIBRARY
  //   -----+----------------+---------------------+------------------
  //   LINK | {value}        | {value}.dll         | {output name}
  //    LIB | {value}        | {value}.dll         | {output name}.dll
  //
  // NAME gives {value}.exe instead of {value}.dll. In MinGW mode the extension
  // follows the kind of the output.
  std::string getImportName(bool asLib);

  void enqueuePath(StringRef path, bool lazy,
                   InputOpt inputOpt = InputOpt::None);

  // Returns a list of chunks of selected symbols.
  std::vector<Chunk *> getChunks() const;

  std::unique_ptr<llvm::TarWriter> tar; // for /linkrepro

  void pullArm64ECIcallHelper();

private:
  // Searches a file from search paths.
  std::optional<StringRef> findFileIfNew(StringRef filename);
  std::optional<StringRef> findLibIfNew(StringRef filename);
  StringRef findFile(StringRef filename);
  StringRef findLib(StringRef filename);
  StringRef findLibMinGW(StringRef filename);

  // LIBMAP: library name data of the openrt layout (manifest.json "libmap").
  void loadLibMap(const llvm::opt::InputArgList &args,
                  const std::string &argv0);
  StringRef mapLibName(StringRef filename);
  llvm::StringMap<std::string> libMap; // canonical name -> file name
  llvm::StringSet<> libMapLogged;

  // INFERASANLIBS: link.exe's /INFERASANLIBS (an option or a .drectve of an
  // object built with /fsanitize=address) puts the ASan runtime in front of
  // the libraries: clang_rt.asan_dynamic-<arch>.lib and, as a whole archive,
  // the dynamic or static runtime thunk, by the C runtime the object names
  // (msvcrt[d] or libcmt[d], also under their libmap names).
  int classifyCrtLib(StringRef name);
  // INFERASANLIBS: a C runtime under a name classifyCrtLib does not know is recognised by the contents of the libraries of the link.
  int crtKindOfLibraries();
  void addInferredAsanLibs(bool dynamicCrt);
  StringRef clangRtArch();
  // SANITIZER-CL-LIBS: the runtime library for a sanitizer library name of
  // cl's objects that is not found, or an empty string.
  std::string clSanitizerLibFallback(StringRef filename);
  bool inferAsanLibsPending = false; // wanted, C runtime not known yet
  bool inferAsanLibsDone = false;
  bool inferAsanLibsOff = false;     // /INFERASANLIBS:NO on the command line
  bool inferAsanSawDynamicCrt = false;
  bool inferAsanSawCrt = false; // any C runtime named: an object, /DEFAULTLIB
                                // or an input
  // /TIME+: the lines link.exe 14.51 prints.
  void printTimePlus(std::chrono::steady_clock::time_point start,
                     std::chrono::steady_clock::time_point pass2,
                     std::chrono::steady_clock::time_point end);

  // Determines the location of the sysroot based on `args`, environment, etc.
  // argv0 locates the openrt-<ver> layout (BIN-RELATIVE-LOOKUP).
  void detectWinSysRoot(const llvm::opt::InputArgList &args,
                        const std::string &argv0);

  // Adds various search paths based on the sysroot.  Must only be called once
  // config.machine has been set.
  void addWinSysRootLibSearchPaths();

  void setMachine(llvm::COFF::MachineTypes machine);
  llvm::Triple::ArchType getArch();

  uint64_t getDefaultImageBase();

  bool isDecorated(StringRef sym);

  InputFile *addObjectFile(COFFLinkerContext &ctx, MemoryBufferRef mb,
                           StringRef archiveName, uint64_t offsetInArchive,
                           bool lazy);

  std::string getMapFile(const llvm::opt::InputArgList &args,
                         llvm::opt::OptSpecifier os,
                         llvm::opt::OptSpecifier osFile);

  std::string getImplibPath();

  // Write fullly resolved path to repro file if /linkreprofullpathrsp
  // is specified.
  void handleReproFile(StringRef path, InputOpt inputOpt);

  void createImportLibrary(bool asLib);

  // Outside MinGW mode: fixes up the exports, writes the import library and
  // the .exp as link.exe does (/NOIMPLIB, /NOEXP), prints its "Creating
  // library" line and assigns the ordinals.
  void createImportFiles(bool asLib);
  bool importFilesDone = false;
  size_t importFilesExportCount = 0;

  // Used by the resolver to parse .drectve section contents.
  void parseDirectives(InputFile *file);

  // Parse an /order file. If an option is given, the linker places COMDAT
  // sections int he same order as their names appear in the given file.
  void parseOrderFile(StringRef arg);

  void parseCallGraphFile(StringRef path);

  void parsePDBAltPath();

  // Parses LIB environment which contains a list of search paths.
  void addLibSearchPaths();

  // Library search path. The first element is always "" (current directory).
  std::vector<StringRef> searchPaths;

  // Convert resource files and potentially merge input resource object
  // trees into one resource tree.
  void convertResources();

  void maybeExportMinGWSymbols(const llvm::opt::InputArgList &args);

  // We don't want to add the same file more than once.
  // Files are uniquified by their filesystem and file number.
  std::set<llvm::sys::fs::UniqueID> visitedFiles;

  std::set<std::string> visitedLibs;
  // Object files given more than once (LNK4042), as given the second time.
  std::vector<std::string> duplicateObjects;

  // The first /WHOLEARCHIVE:x that is no library (LNK1356).
  std::string badWholeArchive;

  void addBuffer(std::unique_ptr<MemoryBuffer> mb, bool wholeArchive,
                 bool lazy);
  void addArchiveBuffer(MemoryBufferRef mbref, StringRef symName,
                        StringRef parentName, uint64_t offsetInArchive,
                        bool lazy);
  void addThinArchiveBuffer(MemoryBufferRef mbref, StringRef symName,
                            bool lazy);

  void stopIfForeign(InputFile *file); // LNK1112, LNK1392
  void searchRemainingLibraries();
  size_t librariesChecked = 0;
  bool foreignLibrariesShown = false;

  void printSearching(StringRef lib);
  void printArchiveLoad(StringRef lib, StringRef member, StringRef symName,
                        InputFile *ref);
  std::string lastSearched; // the library the last "Searching" line named

  void enqueueTask(std::function<void()> task);
  bool run();

  std::list<std::function<void()>> taskQueue;
  std::vector<MemoryBufferRef> resources;

  llvm::DenseSet<StringRef> excludedSymbols;

  COFFLinkerContext &ctx;

  llvm::ToolsetLayout vsLayout = llvm::ToolsetLayout::OlderVS;
  std::string vcToolChainPath;
  llvm::SmallString<128> diaPath;
  bool useWinSysRootLibPath = false;
  bool vcAutodetect = false; // /vcautodetect given (last of the two flags)
  std::string missingLibNote; // printed before LNK1181 for a .lib; may be empty
  llvm::SmallString<128> universalCRTLibPath;
  int sdkMajor = 0;
  llvm::SmallString<128> windowsSdkLibPath;

  // For linkreprofullpathrsp
  std::unique_ptr<llvm::raw_fd_ostream> reproFile;

  // Functions below this line are defined in DriverUtils.cpp.

  void printHelp(const char *argv0);

  // Parses a string in the form of "<integer>[,<integer>]". optArg, the
  // option, names a bad value as link.exe does (LNK1147).
  void parseNumbers(StringRef arg, uint64_t *addr, uint64_t *size = nullptr,
                    const llvm::opt::Arg *optArg = nullptr);

  void parseGuard(const llvm::opt::Arg *arg);

  // The /guard checks that need the target machine.
  void checkGuardForMachine();

  // Parses a string in the form of "<integer>[.<integer>]".
  // Minor's default value is 0.
  void parseVersion(StringRef arg, uint32_t *major, uint32_t *minor,
                    const llvm::opt::Arg *optArg = nullptr);

  // Parses a string in the form of "<subsystem>[,<integer>[.<integer>]]".
  void parseSubsystem(StringRef arg, WindowsSubsystem *sys, uint32_t *major,
                      uint32_t *minor, bool *gotVersion = nullptr,
                      const llvm::opt::Arg *optArg = nullptr);

  void parseMerge(StringRef);
  void parsePDBPageSize(StringRef);
  void parseSectionLayout(StringRef);

  void parseSameAddress(StringRef);

  // Parses a MS-DOS stub file
  void parseDosStub(StringRef path);

  // Parses a string in the form of "[:<integer>]"
  void parseFunctionPadMin(llvm::opt::Arg *a);

  // Parses a string in the form of "[:<integer>]"
  void parseDependentLoadFlags(llvm::opt::Arg *a);

  // Parses a string in the form of "EMBED[,=<integer>]|NO".
  void parseManifest(StringRef arg);

  // Parses a string in the form of "level=<string>|uiAccess=<string>"
  void parseManifestUAC(StringRef arg);

  // Parses /delay:(unload|nobind). Defined in DelayLoadOptions.cpp.
  void parseDelay(StringRef arg);

  // Parses a string in the form of "cd|net[,(cd|net)]*"
  void parseSwaprun(StringRef arg);

  // Create a resource file containing a manifest XML.
  std::unique_ptr<MemoryBuffer> createManifestRes();
  void createSideBySideManifest();
  std::string createDefaultXml();
  std::string createManifestXmlWithInternalMt(StringRef defaultXml);
  std::string createManifestXmlWithExternalMt(StringRef defaultXml);
  std::string createManifestXml();

  std::unique_ptr<llvm::WritableMemoryBuffer>
  createMemoryBufferForManifestRes(size_t manifestRes);

  // Used for dllexported symbols.
  Export parseExport(StringRef arg);

  // Parses a string in the form of "key=value" and check
  // if value matches previous values for the key.
  // This feature used in the directive section to reject
  // incompatible objects.
  void checkFailIfMismatch(StringRef arg, InputFile *source);

  // Convert Windows resource files (.res files) to a .obj file.
  MemoryBufferRef convertResToCOFF(ArrayRef<MemoryBufferRef> mbs,
                                   ArrayRef<ObjFile *> objs);

  // Create export thunks for exported and patchable Arm64EC function symbols.
  void createECExportThunks();
  void maybeCreateECExportThunk(StringRef name, Symbol *&sym);

  bool ltoCompilationDone = false;
};

// Create enum with OPT_xxx values for each option in Options.td
enum {
  OPT_INVALID = 0,
#define OPTION(...) LLVM_MAKE_OPT_ID(__VA_ARGS__),
#include "Options.inc"
#undef OPTION
};

// /dynamicdeopt: the twin of a file, a.obj -> a.alt.obj (Driver.cpp).
std::string getDynamicDeoptName(StringRef path, StringRef suffix);

// A '/' argument that is not an existing file: link.exe reads it as an
// option; ArgParser::parse reports it (LNK4044 or LNK1146) (DriverUtils.cpp).
bool isSlashOptionArg(StringRef arg);

// Writes the export file (.exp) of symtab's exports (ExpFile.cpp).
void writeExportFile(COFFLinkerContext &ctx, SymbolTable &symtab,
                     StringRef path, StringRef dllName);

} // namespace lld::coff

#endif
