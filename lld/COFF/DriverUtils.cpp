//===- DriverUtils.cpp ----------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file contains utility functions for the driver. Because there
// are so many small functions, we created this separate file to make
// Driver.cpp less cluttered.
//
//===----------------------------------------------------------------------===//

#include "COFFLinkerContext.h"
#include "Driver.h"
#include "Symbols.h"
#include "lld/Common/ErrorHandler.h"
#include "lld/Common/Memory.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/ADT/StringSwitch.h"
#include "llvm/BinaryFormat/COFF.h"
#include "llvm/IR/Mangler.h"
#include "llvm/Object/COFF.h"
#include "llvm/Object/WindowsMachineFlag.h"
#include "llvm/Object/WindowsResource.h"
#include "llvm/Option/Arg.h"
#include "llvm/Option/ArgList.h"
#include "llvm/Option/Option.h"
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/ConvertUTF.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/MathExtras.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/Process.h"
#include "llvm/Support/Program.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/ToolDrivers/llvm-lib/LinkDefFile.h"
#include "llvm/WindowsManifest/WindowsManifestMerger.h"
#include <memory>
#include <optional>
#include <tuple>

using namespace llvm::COFF;
using namespace llvm::object;
using namespace llvm::opt;
using namespace llvm;
using llvm::sys::Process;

namespace lld {
namespace coff {
namespace {

const uint16_t SUBLANG_ENGLISH_US = 0x0409;
const uint16_t RT_MANIFEST = 24;

class Executor {
public:
  explicit Executor(StringRef s) : prog(saver().save(s)) {}
  void add(StringRef s) { args.push_back(saver().save(s)); }
  void add(std::string &s) { args.push_back(saver().save(s)); }
  void add(Twine s) { args.push_back(saver().save(s)); }
  void add(const char *s) { args.push_back(saver().save(s)); }

  void run() {
    ErrorOr<std::string> exeOrErr = sys::findProgramByName(prog);
    if (auto ec = exeOrErr.getError())
      fatal("unable to find " + prog + " in PATH: " + ec.message());
    StringRef exe = saver().save(*exeOrErr);
    args.insert(args.begin(), exe);

    if (sys::ExecuteAndWait(args[0], args) != 0)
      fatal("ExecuteAndWait failed: " +
            llvm::join(args.begin(), args.end(), " "));
  }

private:
  StringRef prog;
  std::vector<StringRef> args;
};

} // anonymous namespace

// A bad option value as link.exe 14.51 names it (probed): the option as
// written, without its '/' or '-'.
std::string coff::optionText(const opt::Arg *arg) {
  return (arg->getSpelling().drop_front() + arg->getValue()).str();
}

//   LINK : fatal error LNK1147: invalid number specified with option '/BASE:zz'
void coff::badOptionNumber(COFFLinkerContext &ctx, const opt::Arg *arg) {
  lnkFatal(ctx, 1147,
           "invalid number specified with option '/" + optionText(arg) + "'");
}

//   LINK : fatal error LNK1117: syntax error in option 'SUBSYSTEM:bogus'
void coff::badOptionSyntax(COFFLinkerContext &ctx, const opt::Arg *arg) {
  lnkFatal(ctx, 1117, "syntax error in option '" + optionText(arg) + "'");
}

// Parses a string in the form of "<integer>[,<integer>]".
void LinkerDriver::parseNumbers(StringRef arg, uint64_t *addr, uint64_t *size,
                                const opt::Arg *optArg) {
  auto [s1, s2] = arg.split(',');
  bool bad1 = s1.getAsInteger(0, *addr);
  bool bad2 = size && !s2.empty() && s2.getAsInteger(0, *size);
  if ((bad1 || bad2) && optArg && !ctx.config.mingw)
    badOptionNumber(ctx, optArg);
  if (bad1)
    Fatal(ctx) << "invalid number: " << s1;
  if (bad2)
    Fatal(ctx) << "invalid number: " << s2;
}

// Parses a string in the form of "<integer>[.<integer>]".
// If second number is not present, Minor is set to 0.
// link.exe 14.51 (probed): a malformed version is LNK1117, a number above
// 65535 LNK1147.
void LinkerDriver::parseVersion(StringRef arg, uint32_t *major, uint32_t *minor,
                                const opt::Arg *optArg) {
  auto [s1, s2] = arg.split('.');
  bool bad1 = s1.getAsInteger(10, *major);
  *minor = 0;
  bool bad2 = !s2.empty() && s2.getAsInteger(10, *minor);
  if (optArg && !ctx.config.mingw) {
    if (bad1 || bad2)
      badOptionSyntax(ctx, optArg);
    if (*major > 65535 || *minor > 65535)
      badOptionNumber(ctx, optArg);
  }
  if (bad1)
    Fatal(ctx) << "invalid number: " << s1;
  if (bad2)
    Fatal(ctx) << "invalid number: " << s2;
}

// link.exe 14.51 (measured): every /guard option, and every item of its comma
// list, changes the state in the order given; "no" clears all of it.
void LinkerDriver::parseGuard(const opt::Arg *optArg) {
  struct Item {
    StringRef name;
    unsigned set;
    unsigned clear;
  };
  static const Item items[] = {
      {"no", 0, ~0U},
      {"cf", CF | LongJmp | ExportInfo, 0},
      {"longjmp", LongJmp, 0},
      {"nolongjmp", 0, LongJmp},
      {"ehcont", EHCont, 0},
      {"noehcont", 0, EHCont},
      {"exportsuppress", ExportInfo | ExportSuppress, 0},
      {"noexportsuppress", 0, ExportInfo | ExportSuppress},
      {"xfg", GuardXFG, 0},
      {"noxfg", 0, GuardXFG},
      {"cfw", GuardCFW, 0},
      {"retpoline", GuardRetpoline, 0},
      {"noretpoline", 0, GuardRetpoline},
      {"mixed", GuardMixed, 0},
      {"nomixed", 0, GuardMixed},
      {"delayloadsignret", GuardDelayLoadSignRet, 0},
      {"nodelayloadsignret", 0, GuardDelayLoadSignRet},
  };
  SmallVector<StringRef, 4> splitArgs;
  StringRef(optArg->getValue()).split(splitArgs, ",");
  unsigned &state = ctx.config.guardCF;
  for (StringRef arg : splitArgs) {
    const Item *item = llvm::find_if(
        items, [&](const Item &i) { return arg.equals_insensitive(i.name); });
    if (item == std::end(items)) {
      if (!ctx.config.mingw)
        badOptionSyntax(ctx, optArg);
      Fatal(ctx) << "invalid argument to /guard: " << arg;
    }
    state = (state & ~item->clear) | item->set;
    // In MinGW mode longjmp and ehcont imply cf, and exports have no flags.
    if (ctx.config.mingw) {
      if (item->set & (LongJmp | EHCont))
        state |= CF;
      state &= ~(ExportInfo | ExportSuppress);
    }
  }
}

void LinkerDriver::checkGuardForMachine() {
  unsigned &state = ctx.config.guardCF;
  if (!ctx.config.mingw) {
    // link.exe 14.51 (probed for x86 and ARM64).
    auto refuse = [&](StringRef opt, StringRef machine) {
      lnkFatal(ctx, 1246,
               "'/GUARD:" + opt + "' not compatible with '" + machine +
                   "' target machine; link without '/GUARD:" + opt + "'");
    };
    if (ctx.config.machine == I386 && (state & EHCont))
      refuse("EHCONT", "x86");
    if (ctx.config.machine == I386 && (state & GuardXFG))
      refuse("XFG", "x86");
    if (ctx.config.machine == ARM64 && (state & GuardXFG))
      refuse("XFG", "ARM64");
  }
  // Known to link.exe, without an effect here: never silent.
  auto ignore = [&](unsigned bit, StringRef name) {
    if (state & bit)
      Warn(ctx) << "ignoring /guard:" << name << ": not supported by lld-link";
  };
  ignore(GuardXFG, "xfg");
  ignore(GuardCFW, "cfw");
  ignore(GuardRetpoline, "retpoline");
  ignore(GuardMixed, "mixed");
  ignore(GuardDelayLoadSignRet, "delayloadsignret");
  state &= GuardSupported;
}

// Parses a string in the form of "<subsystem>[,<integer>[.<integer>]]".
void LinkerDriver::parseSubsystem(StringRef arg, WindowsSubsystem *sys,
                                  uint32_t *major, uint32_t *minor,
                                  bool *gotVersion, const opt::Arg *optArg) {
  auto [sysStr, ver] = arg.split(',');
  std::string sysStrLower = sysStr.lower();
  *sys = StringSwitch<WindowsSubsystem>(sysStrLower)
             .Case("boot_application", IMAGE_SUBSYSTEM_WINDOWS_BOOT_APPLICATION)
             .Case("console", IMAGE_SUBSYSTEM_WINDOWS_CUI)
             .Case("default", IMAGE_SUBSYSTEM_UNKNOWN)
             .Case("efi_application", IMAGE_SUBSYSTEM_EFI_APPLICATION)
             .Case("efi_boot_service_driver",
                   IMAGE_SUBSYSTEM_EFI_BOOT_SERVICE_DRIVER)
             .Case("efi_rom", IMAGE_SUBSYSTEM_EFI_ROM)
             .Case("efi_runtime_driver", IMAGE_SUBSYSTEM_EFI_RUNTIME_DRIVER)
             .Case("native", IMAGE_SUBSYSTEM_NATIVE)
             .Case("posix", IMAGE_SUBSYSTEM_POSIX_CUI)
             .Case("windows", IMAGE_SUBSYSTEM_WINDOWS_GUI)
             .Case("xbox", IMAGE_SUBSYSTEM_XBOX)
             .Default(IMAGE_SUBSYSTEM_UNKNOWN);
  if (*sys == IMAGE_SUBSYSTEM_UNKNOWN && sysStrLower != "default") {
    if (optArg && !ctx.config.mingw)
      badOptionSyntax(ctx, optArg);
    Fatal(ctx) << "unknown subsystem: " << sysStr;
  }
  if (!ver.empty())
    parseVersion(ver, major, minor, optArg);
  if (gotVersion)
    *gotVersion = !ver.empty();
}

// Parse a string of the form of "<from>=<to>".
// Results are directly written to Config.
void LinkerDriver::parseMerge(StringRef s) {
  auto [from, to] = s.split('=');
  if (from.empty() || to.empty())
    Fatal(ctx) << "/merge: invalid argument: " << s;
  if (from == ".rsrc" || to == ".rsrc")
    Fatal(ctx) << "/merge: cannot merge '.rsrc' with any section";
  if (from == ".reloc" || to == ".reloc")
    Fatal(ctx) << "/merge: cannot merge '.reloc' with any section";
  // link.exe 14.51 (probed): with and without /guard.
  if (!ctx.config.mingw && (from == ".didat" || to == ".didat"))
    lnkFatal(ctx, 1272, "cannot merge '.didat' with any section");
  auto pair = ctx.config.merge.insert(std::make_pair(from, to));
  bool inserted = pair.second;
  if (!inserted) {
    StringRef existing = pair.first->second;
    if (existing != to)
      Warn(ctx) << s << ": already merged into " << existing;
  }
}

void LinkerDriver::parsePDBPageSize(StringRef s) {
  int v;
  if (s.getAsInteger(0, v)) {
    Err(ctx) << "/pdbpagesize: invalid argument: " << s;
    return;
  }
  if (v != 4096 && v != 8192 && v != 16384 && v != 32768) {
    Err(ctx) << "/pdbpagesize: invalid argument: " << s;
    return;
  }

  ctx.config.pdbPageSize = v;
}

static uint32_t parseSectionAttributes(COFFLinkerContext &ctx, StringRef s) {
  uint32_t ret = 0;
  for (char c : s.lower()) {
    switch (c) {
    case 'd':
      ret |= IMAGE_SCN_MEM_DISCARDABLE;
      break;
    case 'e':
      ret |= IMAGE_SCN_MEM_EXECUTE;
      break;
    case 'k':
      ret |= IMAGE_SCN_MEM_NOT_CACHED;
      break;
    case 'p':
      ret |= IMAGE_SCN_MEM_NOT_PAGED;
      break;
    case 'r':
      ret |= IMAGE_SCN_MEM_READ;
      break;
    case 's':
      ret |= IMAGE_SCN_MEM_SHARED;
      break;
    case 'w':
      ret |= IMAGE_SCN_MEM_WRITE;
      break;
    default:
      Fatal(ctx) << "/section: invalid argument: " << s;
    }
  }
  return ret;
}

// Parses /section option argument.
void LinkerDriver::parseSection(StringRef s) {
  auto [name, attrs] = s.split(',');
  if (name.empty() || attrs.empty())
    Fatal(ctx) << "/section: invalid argument: " << s;
  ctx.config.section[name] = parseSectionAttributes(ctx, attrs);
}

// Parses /sectionlayout: option argument.
void LinkerDriver::parseSectionLayout(StringRef path) {
  if (path.starts_with("@"))
    path = path.substr(1);
  std::unique_ptr<MemoryBuffer> layoutFile =
      CHECK(MemoryBuffer::getFile(path), "could not open " + path);
  StringRef content = layoutFile->getBuffer();
  int index = 0;

  while (!content.empty()) {
    size_t pos = content.find_first_of("\r\n");
    StringRef line;

    if (pos == StringRef::npos) {
      line = content;
      content = StringRef();
    } else {
      line = content.substr(0, pos);
      content = content.substr(pos).ltrim("\r\n");
    }

    line = line.trim();
    if (line.empty())
      continue;

    StringRef sectionName = line.split(' ').first;

    if (ctx.config.sectionOrder.count(sectionName.str())) {
      Warn(ctx) << "duplicate section '" << sectionName.str()
                << "' in section layout file, ignoring";
      continue;
    }

    ctx.config.sectionOrder[sectionName.str()] = index++;
  }
}

void LinkerDriver::parseDosStub(StringRef path) {
  std::unique_ptr<MemoryBuffer> stub =
      CHECK(MemoryBuffer::getFile(path), "could not open " + path);
  size_t bufferSize = stub->getBufferSize();
  const char *bufferStart = stub->getBufferStart();
  // MS link.exe compatibility:
  // 1. stub must be greater than or equal to 64 bytes
  // 2. stub must start with a valid dos signature 'MZ'
  if (bufferSize < 64)
    Err(ctx) << "/stub: stub must be greater than or equal to 64 bytes: "
             << path;
  if (bufferStart[0] != 'M' || bufferStart[1] != 'Z')
    Err(ctx) << "/stub: invalid DOS signature: " << path;
  ctx.config.dosStub = std::move(stub);
}

// Parses /functionpadmin option argument.
void LinkerDriver::parseFunctionPadMin(llvm::opt::Arg *a) {
  StringRef arg = a->getNumValues() ? a->getValue() : "";
  if (!arg.empty()) {
    // Optional padding in bytes is given.
    if (arg.getAsInteger(0, ctx.config.functionPadMin)) {
      if (!ctx.config.mingw)
        badOptionNumber(ctx, a);
      Err(ctx) << "/functionpadmin: invalid argument: " << arg;
    }
    return;
  }
  // No optional argument given.
  // Set default padding based on machine, similar to link.exe.
  // There is no default padding for ARM platforms.
  if (ctx.config.machine == I386) {
    ctx.config.functionPadMin = 5;
  } else if (ctx.config.machine == AMD64) {
    ctx.config.functionPadMin = 6;
  } else {
    Err(ctx) << "/functionpadmin: invalid argument for this machine: " << arg;
  }
}

// Parses /dependentloadflag option argument.
void LinkerDriver::parseDependentLoadFlags(llvm::opt::Arg *a) {
  StringRef arg = a->getNumValues() ? a->getValue() : "";
  if (!arg.empty()) {
    if (arg.getAsInteger(0, ctx.config.dependentLoadFlags)) {
      if (!ctx.config.mingw)
        badOptionNumber(ctx, a);
      Err(ctx) << "/dependentloadflag: invalid argument: " << arg;
    }
    return;
  }
  // link.exe 14.51 (probed) wants the value, although MSDN describes it as
  // optional.
  if (!ctx.config.mingw)
    lnkFatal(ctx, 1146,
             "no argument specified with option '/" +
                 Twine(a->getSpelling().drop_front()) + "'");
  Err(ctx) << "/dependentloadflag: no argument specified";
}

// Parses a string in the form of "EMBED[,=<integer>]|NO".
// Results are directly written to
// Config.
void LinkerDriver::parseManifest(StringRef arg) {
  if (arg.equals_insensitive("no")) {
    ctx.config.manifest = Configuration::No;
    return;
  }
  if (!arg.starts_with_insensitive("embed"))
    Fatal(ctx) << "invalid option " << arg;
  ctx.config.manifest = Configuration::Embed;
  arg = arg.substr(strlen("embed"));
  if (arg.empty())
    return;
  if (!arg.starts_with_insensitive(",id="))
    Fatal(ctx) << "invalid option " << arg;
  arg = arg.substr(strlen(",id="));
  if (arg.getAsInteger(0, ctx.config.manifestID))
    Fatal(ctx) << "invalid option " << arg;
}

// /MANIFESTUAC:NO leaves <trustInfo> out. Any other value goes into the
// manifest as it stands, <requestedExecutionLevel VALUE/>: link.exe 14.51
// (probed) checks nothing and adds no attribute that is not given.
void LinkerDriver::parseManifestUAC(StringRef arg) {
  ctx.config.manifestUAC = !arg.equals_insensitive("no");
  if (ctx.config.manifestUAC)
    ctx.config.manifestUACText = arg;
}

// Parses a string in the form of "cd|net[,(cd|net)]*"
// Results are directly written to Config.
void LinkerDriver::parseSwaprun(StringRef arg) {
  do {
    auto [swaprun, newArg] = arg.split(',');
    if (swaprun.equals_insensitive("cd"))
      ctx.config.swaprunCD = true;
    else if (swaprun.equals_insensitive("net"))
      ctx.config.swaprunNet = true;
    else if (swaprun.empty())
      Err(ctx) << "/swaprun: missing argument";
    else
      Err(ctx) << "/swaprun: invalid argument: " << swaprun;
    // To catch trailing commas, e.g. `/spawrun:cd,`
    if (newArg.empty() && arg.ends_with(","))
      Err(ctx) << "/swaprun: missing argument";
    arg = newArg;
  } while (!arg.empty());
}

void LinkerDriver::parseSameAddress(StringRef arg) {
  auto mangledName = getArm64ECMangledFunctionName(arg);
  Symbol *sym = ctx.symtab.addUndefined(mangledName ? *mangledName : arg);

  // MSVC appears to generate thunks even for non-hybrid ARM64EC images.
  // As a side effect, the native symbol is pulled in. Since this is used
  // in the CRT for thread-local constructors, it results in the image
  // containing unnecessary native code. As these thunks don't appear to
  // be useful, we limit this behavior to actual hybrid targets. This may
  // change if compatibility becomes necessary.
  if (ctx.config.machine != ARM64X)
    return;
  Symbol *nativeSym = ctx.hybridSymtab->addUndefined(arg);
  ctx.config.sameAddresses.emplace_back(sym, nativeSym);
}

// An RAII temporary file class that automatically removes a temporary file.
namespace {
class TemporaryFile {
public:
  TemporaryFile(COFFLinkerContext &ctx, StringRef prefix, StringRef extn,
                StringRef contents = "")
      : ctx(ctx) {
    SmallString<128> s;
    if (auto ec = sys::fs::createTemporaryFile("lld-" + prefix, extn, s))
      Fatal(ctx) << "cannot create a temporary file: " << ec.message();
    path = std::string(s);

    if (!contents.empty()) {
      std::error_code ec;
      raw_fd_ostream os(path, ec, sys::fs::OF_None);
      if (ec)
        Fatal(ctx) << "failed to open " << path << ": " << ec.message();
      os << contents;
    }
  }

  TemporaryFile(TemporaryFile &&obj) noexcept : ctx(obj.ctx) {
    std::swap(path, obj.path);
  }

  ~TemporaryFile() {
    if (path.empty())
      return;
    if (sys::fs::remove(path))
      Fatal(ctx) << "failed to remove " << path;
  }

  // Returns a memory buffer of this temporary file.
  // Note that this function does not leave the file open,
  // so it is safe to remove the file immediately after this function
  // is called (you cannot remove an opened file on Windows.)
  std::unique_ptr<MemoryBuffer> getMemoryBuffer() {
    // IsVolatile=true forces MemoryBuffer to not use mmap().
    return CHECK(MemoryBuffer::getFile(path, /*IsText=*/false,
                                       /*RequiresNullTerminator=*/false,
                                       /*IsVolatile=*/true),
                 "could not open " + path);
  }

  COFFLinkerContext &ctx;
  std::string path;
};
}

std::string LinkerDriver::createDefaultXml() {
  std::string ret;
  raw_string_ostream os(ret);

  // Emit the XML. Note that we do *not* verify that the XML attributes are
  // syntactically correct. This is intentional for link.exe compatibility.
  os << "<?xml version=\"1.0\" standalone=\"yes\"?>\n"
     << "<assembly xmlns=\"urn:schemas-microsoft-com:asm.v1\"\n"
     << "          manifestVersion=\"1.0\">\n";
  if (ctx.config.manifestUAC) {
    os << "  <trustInfo xmlns=\"urn:schemas-microsoft-com:asm.v3\">\n"
       << "    <security>\n"
       << "      <requestedPrivileges>\n"
       << "         <requestedExecutionLevel " << ctx.config.manifestUACText
       << "/>\n"
       << "      </requestedPrivileges>\n"
       << "    </security>\n"
       << "  </trustInfo>\n";
  }
  for (auto manifestDependency : ctx.config.manifestDependencies) {
    os << "  <dependency>\n"
       << "    <dependentAssembly>\n"
       << "      <assemblyIdentity " << manifestDependency << " />\n"
       << "    </dependentAssembly>\n"
       << "  </dependency>\n";
  }
  os << "</assembly>\n";
  return ret;
}

std::string
LinkerDriver::createManifestXmlWithInternalMt(StringRef defaultXml) {
  std::unique_ptr<MemoryBuffer> defaultXmlCopy =
      MemoryBuffer::getMemBufferCopy(defaultXml);

  windows_manifest::WindowsManifestMerger merger;
  if (auto e = merger.merge(*defaultXmlCopy))
    Fatal(ctx) << "internal manifest tool failed on default xml: "
               << toString(std::move(e));

  for (StringRef filename : ctx.config.manifestInput) {
    std::unique_ptr<MemoryBuffer> manifest =
        check(MemoryBuffer::getFile(filename));
    // Call takeBuffer to include in /reproduce: output if applicable.
    if (auto e = merger.merge(takeBuffer(std::move(manifest))))
      Fatal(ctx) << "internal manifest tool failed on file " << filename << ": "
                 << toString(std::move(e));
  }

  return std::string(merger.getMergedManifest()->getBuffer());
}

std::string
LinkerDriver::createManifestXmlWithExternalMt(StringRef defaultXml) {
  // Create the default manifest file as a temporary file.
  TemporaryFile Default(ctx, "defaultxml", "manifest");
  std::error_code ec;
  raw_fd_ostream os(Default.path, ec, sys::fs::OF_TextWithCRLF);
  if (ec)
    Fatal(ctx) << "failed to open " << Default.path << ": " << ec.message();
  os << defaultXml;
  os.close();

  // Merge user-supplied manifests if they are given.  Since libxml2 is not
  // enabled, we must shell out to Microsoft's mt.exe tool.
  TemporaryFile user(ctx, "user", "manifest");

  Executor e("mt.exe");
  e.add("/manifest");
  e.add(Default.path);
  for (StringRef filename : ctx.config.manifestInput) {
    e.add("/manifest");
    e.add(filename);

    // Manually add the file to the /reproduce: tar if needed.
    if (tar)
      if (auto mbOrErr = MemoryBuffer::getFile(filename))
        takeBuffer(std::move(*mbOrErr));
  }
  e.add("/nologo");
  e.add("/out:" + StringRef(user.path));
  e.run();

  return std::string(
      CHECK(MemoryBuffer::getFile(user.path), "could not open " + user.path)
          .get()
          ->getBuffer());
}

std::string LinkerDriver::createManifestXml() {
  std::string defaultXml = createDefaultXml();
  if (ctx.config.manifestInput.empty())
    return defaultXml;

  if (windows_manifest::isAvailable())
    return createManifestXmlWithInternalMt(defaultXml);

  return createManifestXmlWithExternalMt(defaultXml);
}

std::unique_ptr<WritableMemoryBuffer>
LinkerDriver::createMemoryBufferForManifestRes(size_t manifestSize) {
  size_t resSize = alignTo(
      object::WIN_RES_MAGIC_SIZE + object::WIN_RES_NULL_ENTRY_SIZE +
          sizeof(object::WinResHeaderPrefix) + sizeof(object::WinResIDs) +
          sizeof(object::WinResHeaderSuffix) + manifestSize,
      object::WIN_RES_DATA_ALIGNMENT);
  return WritableMemoryBuffer::getNewMemBuffer(resSize, ctx.config.outputFile +
                                                            ".manifest.res");
}

static void writeResFileHeader(char *&buf) {
  memcpy(buf, COFF::WinResMagic, sizeof(COFF::WinResMagic));
  buf += sizeof(COFF::WinResMagic);
  memset(buf, 0, object::WIN_RES_NULL_ENTRY_SIZE);
  buf += object::WIN_RES_NULL_ENTRY_SIZE;
}

static void writeResEntryHeader(char *&buf, size_t manifestSize,
                                int manifestID) {
  // Write the prefix.
  auto *prefix = reinterpret_cast<object::WinResHeaderPrefix *>(buf);
  prefix->DataSize = manifestSize;
  prefix->HeaderSize = sizeof(object::WinResHeaderPrefix) +
                       sizeof(object::WinResIDs) +
                       sizeof(object::WinResHeaderSuffix);
  buf += sizeof(object::WinResHeaderPrefix);

  // Write the Type/Name IDs.
  auto *iDs = reinterpret_cast<object::WinResIDs *>(buf);
  iDs->setType(RT_MANIFEST);
  iDs->setName(manifestID);
  buf += sizeof(object::WinResIDs);

  // Write the suffix.
  auto *suffix = reinterpret_cast<object::WinResHeaderSuffix *>(buf);
  suffix->DataVersion = 0;
  suffix->MemoryFlags = object::WIN_RES_PURE_MOVEABLE;
  suffix->Language = SUBLANG_ENGLISH_US;
  suffix->Version = 0;
  suffix->Characteristics = 0;
  buf += sizeof(object::WinResHeaderSuffix);
}

// Create a resource file containing a manifest XML.
std::unique_ptr<MemoryBuffer> LinkerDriver::createManifestRes() {
  std::string manifest = createManifestXml();

  std::unique_ptr<WritableMemoryBuffer> res =
      createMemoryBufferForManifestRes(manifest.size());

  char *buf = res->getBufferStart();
  writeResFileHeader(buf);
  writeResEntryHeader(buf, manifest.size(), ctx.config.manifestID);

  // Copy the manifest data into the .res file.
  std::copy(manifest.begin(), manifest.end(), buf);
  return std::move(res);
}

void LinkerDriver::createSideBySideManifest() {
  std::string path = std::string(ctx.config.manifestFile);
  if (path == "")
    path = ctx.config.outputFile + ".manifest";
  std::error_code ec;
  raw_fd_ostream out(path, ec, sys::fs::OF_TextWithCRLF);
  if (ec)
    Fatal(ctx) << "failed to create manifest: " << ec.message();
  out << createManifestXml();
}

// Parse a string in the form of
// "<name>[=<internalname>][,@ordinal[,NONAME]][,DATA][,PRIVATE]"
// or "<name>=<dllname>.<name>".
// Used for parsing /export arguments.
Export LinkerDriver::parseExport(StringRef arg) {
  Export e;
  e.source = ExportSource::Export;

  StringRef rest;
  std::tie(e.name, rest) = arg.split(",");
  if (e.name.empty())
    goto err;

  if (e.name.contains('=')) {
    auto [x, y] = e.name.split("=");

    // If "<name>=<dllname>.<name>".
    if (y.contains(".")) {
      e.name = x;
      e.forwardTo = y;
    } else {
      e.extName = x;
      e.name = y;
      if (e.name.empty())
        goto err;
    }
  }

  // Optional parameters
  // "[,@ordinal[,NONAME]][,DATA][,PRIVATE][,EXPORTAS,exportname]"
  while (!rest.empty()) {
    StringRef tok;
    std::tie(tok, rest) = rest.split(",");
    if (tok.equals_insensitive("noname")) {
      if (e.ordinal == 0)
        goto err;
      e.noname = true;
      continue;
    }
    if (tok.equals_insensitive("data")) {
      e.data = true;
      continue;
    }
    if (tok.equals_insensitive("constant")) {
      e.constant = true;
      continue;
    }
    if (tok.equals_insensitive("private")) {
      e.isPrivate = true;
      continue;
    }
    if (tok.equals_insensitive("exportas")) {
      if (!rest.empty() && !rest.contains(','))
        e.exportAs = rest;
      else
        Err(ctx) << "invalid EXPORTAS value: " << rest;
      break;
    }
    if (tok.starts_with("@")) {
      if (!ctx.config.mingw) {
        e.ordinal = parseLinkOrdinal(tok.substr(1));
        if (!e.ordinal)
          lnkFatal(ctx, 1119, "invalid ordinal number '" + tok.substr(1) + "'");
        continue;
      }
      int32_t ord;
      if (tok.substr(1).getAsInteger(0, ord))
        goto err;
      if (ord <= 0 || 65535 < ord)
        goto err;
      e.ordinal = ord;
      continue;
    }
    goto err;
  }
  return e;

err:
  Fatal(ctx) << "invalid /export: " << arg;
  llvm_unreachable("");
}

// Parses a string in the form of "key=value" and check
// if value matches previous values for the same key.
void LinkerDriver::checkFailIfMismatch(StringRef arg, InputFile *source) {
  auto [k, v] = arg.split('=');
  if (k.empty() || v.empty())
    Fatal(ctx) << "/failifmismatch: invalid argument: " << arg;
  std::pair<StringRef, InputFile *> existing = ctx.config.mustMatch[k];
  if (!existing.first.empty() && v != existing.first) {
    std::string sourceStr = source ? toString(source) : "cmd-line";
    std::string existingStr =
        existing.second ? toString(existing.second) : "cmd-line";
    Fatal(ctx) << "/failifmismatch: mismatch detected for '" << k << "':\n>>> "
               << existingStr << " has value " << existing.first << "\n>>> "
               << sourceStr << " has value " << v;
  }
  ctx.config.mustMatch[k] = {v, source};
}

// Convert Windows resource files (.res files) to a .obj file.
// Does what cvtres.exe does, but in-process and cross-platform.
MemoryBufferRef LinkerDriver::convertResToCOFF(ArrayRef<MemoryBufferRef> mbs,
                                               ArrayRef<ObjFile *> objs) {
  object::WindowsResourceParser parser(/* MinGW */ ctx.config.mingw);

  std::vector<std::string> duplicates;
  for (MemoryBufferRef mb : mbs) {
    std::unique_ptr<object::Binary> bin = check(object::createBinary(mb));
    object::WindowsResource *rf = dyn_cast<object::WindowsResource>(bin.get());
    if (!rf)
      Fatal(ctx) << "cannot compile non-resource file as resource";

    if (auto ec = parser.parse(rf, duplicates))
      Fatal(ctx) << toString(std::move(ec));
  }

  // Note: This processes all .res files before all objs. Ideally they'd be
  // handled in the same order they were linked (to keep the right one, if
  // there are duplicates that are tolerated due to forceMultipleRes).
  for (ObjFile *f : objs) {
    object::ResourceSectionRef rsf;
    if (auto ec = rsf.load(f->getCOFFObj()))
      Fatal(ctx) << toString(f) << ": " << toString(std::move(ec));

    if (auto ec = parser.parse(rsf, f->getName(), duplicates))
      Fatal(ctx) << toString(std::move(ec));
  }

  if (ctx.config.mingw)
    parser.cleanUpManifests(duplicates);

  for (const auto &dupeDiag : duplicates)
    if (ctx.config.forceMultipleRes)
      Warn(ctx) << dupeDiag;
    else
      Err(ctx) << dupeDiag;

  Expected<std::unique_ptr<MemoryBuffer>> e =
      llvm::object::writeWindowsResourceCOFF(ctx.config.machine, parser,
                                             ctx.config.timestamp);
  if (!e)
    Fatal(ctx) << "failed to write .res to COFF: " << toString(e.takeError());

  MemoryBufferRef mbref = **e;
  make<std::unique_ptr<MemoryBuffer>>(std::move(*e)); // take ownership
  return mbref;
}

// Create OptTable

#define OPTTABLE_STR_TABLE_CODE
#include "Options.inc"
#undef OPTTABLE_STR_TABLE_CODE

// Create prefix string literals used in Options.td
#define OPTTABLE_PREFIXES_TABLE_CODE
#include "Options.inc"
#undef OPTTABLE_PREFIXES_TABLE_CODE

// Create table mapping all options defined in Options.td
static constexpr llvm::opt::OptTable::Info infoTable[] = {
#define OPTION(...) LLVM_CONSTRUCT_OPT_INFO(__VA_ARGS__),
#include "Options.inc"
#undef OPTION
};

COFFOptTable::COFFOptTable()
    : GenericOptTable(OptionStrTable, OptionPrefixesTable, infoTable, true) {}

// Set color diagnostics according to --color-diagnostics={auto,always,never}
// or --no-color-diagnostics flags.
static void handleColorDiagnostics(COFFLinkerContext &ctx,
                                   opt::InputArgList &args) {
  auto *arg = args.getLastArg(OPT_color_diagnostics, OPT_color_diagnostics_eq,
                              OPT_no_color_diagnostics);
  if (!arg)
    return;
  if (arg->getOption().getID() == OPT_color_diagnostics) {
    ctx.e.errs().enable_colors(true);
  } else if (arg->getOption().getID() == OPT_no_color_diagnostics) {
    ctx.e.errs().enable_colors(false);
  } else {
    StringRef s = arg->getValue();
    if (s == "always")
      ctx.e.errs().enable_colors(true);
    else if (s == "never")
      ctx.e.errs().enable_colors(false);
    else if (s != "auto")
      Err(ctx) << "unknown option: --color-diagnostics=" << s;
  }
}

static cl::TokenizerCallback getQuotingStyle(COFFLinkerContext &ctx,
                                             opt::InputArgList &args) {
  if (auto *arg = args.getLastArg(OPT_rsp_quoting)) {
    StringRef s = arg->getValue();
    if (s != "windows" && s != "posix")
      Err(ctx) << "invalid response file quoting: " << s;
    if (s == "windows")
      return cl::TokenizeWindowsCommandLine;
    return cl::TokenizeGNUCommandLine;
  }
  // The COFF linker always defaults to Windows quoting.
  return cl::TokenizeWindowsCommandLine;
}

ArgParser::ArgParser(COFFLinkerContext &c) : ctx(c) {}

// F148: link.exe expands '*' and '?' in input file names wherever they come
// from: the command line, response files (MSBuild always uses one; vcpkg's
// autolink passes "<dir>\*.lib") and %LINK%. Probed with link 14.51.36231:
// - only the file-name part is a pattern, matched without regard to case;
//   a wildcard in the directory part matches nothing;
// - names are relative to the current directory, never searched in /LIBPATH
//   or %LIB%; directories are skipped;
// - the matches take the place of the pattern, in name order, and keep the
//   directory as written; the first input names the output (ma*n.obj ->
//   main.exe);
// - no match: the argument is dropped without a diagnostic;
// - options (/defaultlib:x*.lib, ...) are not expanded.
// The Windows host already expands the command line (with the pattern kept on
// no match); this covers the rest, and the no-match case.
static bool matchWildcardNoCase(StringRef pat, StringRef name) {
  size_t p = 0, n = 0, starP = StringRef::npos, starN = 0;
  while (n < name.size()) {
    if (p < pat.size() &&
        (pat[p] == '?' || toUpper(pat[p]) == toUpper(name[n]))) {
      ++p;
      ++n;
    } else if (p < pat.size() && pat[p] == '*') {
      starP = p++;
      starN = n;
    } else if (starP != StringRef::npos) {
      p = starP + 1;
      n = ++starN;
    } else {
      return false;
    }
  }
  while (p < pat.size() && pat[p] == '*')
    ++p;
  return p == pat.size();
}

// NTFS keeps names in upper-case order; sort the same way on every host.
static bool lessNoCaseUpper(StringRef a, StringRef b) {
  for (size_t i = 0, e = std::min(a.size(), b.size()); i != e; ++i)
    if (toUpper(a[i]) != toUpper(b[i]))
      return (unsigned char)toUpper(a[i]) < (unsigned char)toUpper(b[i]);
  return a.size() < b.size();
}

// Appends the expansion of an input file name to out. Returns false if arg is
// not a pattern.
static bool expandInputWildcard(StringRef arg,
                                SmallVectorImpl<const char *> &out) {
  if (arg.find_first_of("*?") == StringRef::npos || arg.starts_with("\\\\?\\"))
    return false;
  StringRef pat = sys::path::filename(arg, sys::path::Style::windows);
  StringRef dir = arg.drop_back(pat.size());
  // "/x*": an unknown option to link.exe (LNK4044), not a path.
  if (dir == "/")
    return false;
  if (pat.empty() || dir.find_first_of("*?") != StringRef::npos)
    return true;
  std::vector<std::string> names;
  std::error_code ec;
  for (sys::fs::directory_iterator it(dir.empty() ? "." : dir, ec), end;
       !ec && it != end; it.increment(ec)) {
    StringRef name = sys::path::filename(it->path());
    if (name == "." || name == ".." || !matchWildcardNoCase(pat, name) ||
        sys::fs::is_directory(it->path()))
      continue;
    names.push_back(name.str());
  }
  llvm::sort(names, [](const std::string &a, const std::string &b) {
    return lessNoCaseUpper(a, b);
  });
  for (const std::string &name : names)
    out.push_back(saver().save(dir + name).data());
  return true;
}

bool isSlashOptionArg(StringRef arg) {
  return arg.starts_with("/") && !sys::fs::exists(arg);
}

// An argument given to an option that takes none, "/NAME:x". link.exe 14.51
// (every name probed) either ignores it and obeys the option,
//   LINK : warning LNK4056: extra arguments ignored for option '/kernel:x'
// or stops: LNK1117 with the option. Other names are unknown options.
enum class FlagArgument { Unknown, Ignored, Rejected };
static FlagArgument classifyFlagArgument(StringRef opt) {
  if (!opt.consume_front("/") || !opt.contains(':'))
    return FlagArgument::Unknown;
  // ("/TIME:NO" is accepted.)
  if (opt.equals_insensitive("time:no"))
    return FlagArgument::Unknown;
  return StringSwitch<FlagArgument>(opt.split(':').first.lower())
      .Cases({"brepro", "emitpogophaseinfo", "ignoreidl", "integritycheck",
              "kernel", "nocoffgrpinfo", "nodbgdirmerge", "noentry", "noexp",
              "noimplib", "nologo", "novcfeature", "profile", "release"},
             FlagArgument::Ignored)
      .Cases({"allowbind",
              "allowisolation",
              "appcontainer",
              "cetcompat",
              "cetcompatstrict",
              "cetdynamicapisinproc",
              "cetipvalidationrelaxed",
              "dll",
              "driver",
              "dynamicbase",
              "dynamicdeopt",
              "fastfail",
              "fixed",
              "force",
              "highentropyva",
              "hotpatchcompatible",
              "incremental",
              "inferasanlibs",
              "largeaddressaware",
              "nxcompat",
              "pdbcompress",
              "safeseh",
              "time",
              "tsaware"},
             FlagArgument::Rejected)
      .Default(FlagArgument::Unknown);
}

// The values of options that take words, checked in command-line order as
// link.exe 14.51 does (probed): an unknown or empty word ("cd,"), or a value
// of the wrong form, is LNK1117 with the whole option.
static void checkOptionWords(COFFLinkerContext &ctx, const opt::Arg *arg) {
  if (arg->getNumValues() != 1)
    return;
  StringRef value = arg->getValue();
  ArrayRef<StringRef> words;
  static constexpr StringRef delay[] = {"unload", "nobind"};
  static constexpr StringRef debugType[] = {"cv", "pdata", "fixup"};
  static constexpr StringRef swapRun[] = {"cd", "net"};
  // (link.exe also knows memcpy; parseGuard stops there.)
  static constexpr StringRef guard[] = {
      "cf",                "no",                "longjmp",
      "nolongjmp",         "ehcont",            "noehcont",
      "exportsuppress",    "noexportsuppress",  "noxfg",
      "xfg",               "memcpy",            "cfw",
      "retpoline",         "noretpoline",       "mixed",
      "nomixed",           "delayloadsignret",  "nodelayloadsignret"};
  static constexpr StringRef mapInfo[] = {"exports"};
  static constexpr StringRef errorReport[] = {"none", "prompt", "queue",
                                              "send"};
  static constexpr StringRef assemblyDebug[] = {"disable"};
  static constexpr StringRef ltcg[] = {
      "incremental", "nostatus", "status", "off", "pginstrument",
      "pgoptimize",  "pgupdate", "pgi",    "pgo", "pgu"};
  static constexpr StringRef verbose[] = {
      "lib",      "ref",  "icf",        "safeseh",
      "clr",      "incr", "unusedlibs", "unuseddelayload",
      "telemetry"};
  switch (arg->getOption().getID()) {
  case OPT_delay:
    words = delay;
    break;
  case OPT_debugtype:
    words = debugType;
    break;
  case OPT_swaprun:
    words = swapRun;
    break;
  case OPT_guard:
    words = guard;
    break;
  case OPT_map_info:
    words = mapInfo;
    break;
  case OPT_errorreport:
    words = errorReport;
    break;
  case OPT_assemblydebug_opt:
    words = assemblyDebug;
    break;
  case OPT_ltcg_opt:
    // One word only.
    if (llvm::none_of(ltcg,
                      [&](StringRef w) { return value.equals_insensitive(w); }))
      badOptionSyntax(ctx, arg);
    return;
  case OPT_verbose_all:
    words = verbose;
    break;
  case OPT_order:
    if (!value.starts_with("@"))
      badOptionSyntax(ctx, arg);
    return;
  case OPT_merge: {
    auto [from, to] = value.split('=');
    if (from.empty() || to.empty())
      badOptionSyntax(ctx, arg);
    return;
  }
  case OPT_section: {
    if (!value.contains(','))
      badOptionSyntax(ctx, arg);
    return;
  }
  default:
    return;
  }
  SmallVector<StringRef, 4> items;
  value.split(items, ',');
  for (StringRef item : items)
    if (llvm::none_of(words,
                      [&](StringRef w) { return item.equals_insensitive(w); }))
      badOptionSyntax(ctx, arg);
}

// The warnings about a number or a machine, in command-line order with the
// other option warnings (link.exe 14.51, probed); LinkerDriver::linkerMain
// then takes the default:
//   LINK : warning LNK4012: invalid value 'bogus', must be 'ARM64, ARM64X,
//   EBC, X64, or X86'; option ignored
//   LINK : warning LNK4043: invalid '/ALIGN' value 3 (must be power of 2);
//   assumed default                      (0 too; the value in decimal)
static void warnOptionValue(COFFLinkerContext &ctx, const opt::Arg *arg) {
  unsigned id = arg->getOption().getID();
  if (id == OPT_machine) {
    if (getMachineType(arg->getValue()) == IMAGE_FILE_MACHINE_UNKNOWN)
      lnkWarn(ctx, 4012,
              Twine("invalid value '") + arg->getValue() +
                  "', must be 'ARM64, ARM64X, EBC, X64, or X86'; option "
                  "ignored");
    return;
  }
  uint64_t value = 0;
  if ((id != OPT_align && id != OPT_filealign) ||
      StringRef(arg->getValue()).getAsInteger(0, value))
    return;
  if (!isPowerOf2_64(value))
    lnkWarn(ctx, 4043,
            Twine("invalid '/") + (id == OPT_align ? "ALIGN" : "FILEALIGN") +
                "' value " + Twine(value) +
                " (must be power of 2); assumed default");
}

// What link.exe 14.51 (probed) reports once every option has been read:
//   LINK : warning LNK4108: /ALIGN specified without /DRIVER; image may not
//   run                                  (once, for a power of two)
//   LINK : fatal error LNK1137: invalid argument '.text,Q' specified with
//   /SECTION
static void checkOptionsRead(COFFLinkerContext &ctx,
                             const opt::InputArgList &args) {
  if (!args.hasArg(OPT_driver))
    for (const opt::Arg *arg : args.filtered(OPT_align)) {
      uint64_t value = 0;
      if (StringRef(arg->getValue()).getAsInteger(0, value) ||
          !isPowerOf2_64(value))
        continue;
      lnkWarn(ctx, 4108, "/ALIGN specified without /DRIVER; image may not run");
      break;
    }
  for (const opt::Arg *arg : args.filtered(OPT_section)) {
    // ("!R", "ALIGN=n" and empty parts are valid there; parseSection stops.)
    StringRef value = arg->getValue();
    StringRef attrs = value.split(',').second;
    if (attrs.find_first_of("!,=") == StringRef::npos &&
        attrs.find_first_not_of("dekprswDEKPRSW") != StringRef::npos)
      lnkFatal(ctx, 1137,
               "invalid argument '" + value + "' specified with /SECTION");
  }
}

// An unknown option as link.exe 14.51 (probed): "/x:" with an empty value,
// or a known option written without its ':' value ("/OUT"), is LNK1146 (exit
// 1146); anything else is
//   LINK : warning LNK4044: unrecognized option '/x'; ignored
// (under /WX or /WX:4044: LNK1218, exit 4044). Never LNK1181.
static void reportUnknownOption(COFFLinkerContext &ctx, StringRef opt) {
  bool needsValue = opt.ends_with(":");
  if (!needsValue && classifyFlagArgument(opt) == FlagArgument::Rejected)
    lnkFatal(ctx, 1117, "syntax error in option '" + opt.drop_front() + "'");
  // link.exe 14.51 (probed) does not know these three without ":<value>".
  static const StringRef unknownBare[] = {"linkrepro", "linkreprofullpathrsp",
                                          "linkreprotarget"};
  if (!needsValue && llvm::none_of(unknownBare, [&](StringRef s) {
        return opt.drop_front().equals_insensitive(s);
      })) {
    std::string withColon = (opt + ":").str();
    const char *argv[] = {withColon.c_str()};
    unsigned missingIndex = 0, missingCount = 0;
    opt::InputArgList parsed =
        ctx.optTable.ParseArgs(argv, missingIndex, missingCount);
    needsValue = llvm::any_of(parsed, [](const opt::Arg *a) {
      return a->getOption().getID() != OPT_INPUT &&
             a->getOption().getID() != OPT_UNKNOWN;
    });
  }
  if (needsValue)
    lnkFatal(ctx, 1146,
             Twine("no argument specified with option '") + opt + "'");
  lnkWarn(ctx, 4044, Twine("unrecognized option '") + opt + "'; ignored");
}

// RSP-ECHO: after its logo link.exe prints the lines of each response file named
// on the command line (14.51, observed: not with /nologo, wherever that is
// given; not those of a file named in a response file): empty lines are left
// out, each argument is followed by one blank, quotes stay.
static void printResponseFile(COFFLinkerContext &ctx, StringRef path) {
  ErrorOr<std::unique_ptr<MemoryBuffer>> mb = MemoryBuffer::getFile(path);
  if (!mb)
    return; // The argument stays as it is and is diagnosed later.
  StringRef text = (*mb)->getBuffer();
  ArrayRef<char> bytes(text.data(), text.size());
  std::string utf8;
  if (hasUTF16ByteOrderMark(bytes)) {
    if (!convertUTF16ToUTF8String(bytes, utf8))
      return;
    text = utf8;
  }
  text.consume_front("\xef\xbb\xbf");
  raw_ostream &os = ctx.e.outs();
  while (!text.empty()) {
    StringRef line;
    std::tie(line, text) = text.split('\n');
    std::string out;
    bool quoted = false;
    for (char c : line.trim()) {
      if (c == '"')
        quoted = !quoted;
      if (quoted || !isSpace(c))
        out += c;
      else if (out.back() != ' ')
        out += ' ';
    }
    if (!out.empty())
      os << out << " \r\n";
  }
}

// link.exe 14.51 checks the values of /WX:nnnn[,nnnn] and /IGNORE:nnnn[,nnnn]
// before anything else, in command-line order (probed): an empty value or one
// that starts with ',' is LNK1146, any item that is not 4000-4999 without a
// leading zero (',' is the only separator; an empty item counts) LNK1147.
// Both come after the logo, which is printed even under /nologo: link.exe
// has not read /nologo yet. /IGNORE takes numbers only, as link.exe's does
// (lld's names longsections and importeddllmain are LNK1147 as well).
static void checkWarningNumbers(COFFLinkerContext &ctx,
                                const opt::InputArgList &args,
                                const opt::Arg *arg, const char *argv0) {
  StringRef value = arg->getValue();
  auto fail = [&](unsigned code, StringRef what) {
    if (!ctx.config.logo)
      printLogo(ctx, argv0);
    lnkFatal(ctx, code,
             Twine(what) + " specified with option '" +
                 args.getArgString(arg->getIndex()) + "'");
  };
  if (value.empty() || value.front() == ',')
    fail(1146, "no argument");
  SmallVector<StringRef, 4> items;
  value.split(items, ',');
  for (StringRef item : items) {
    unsigned code = 0;
    if (item.empty() || item.front() == '0' ||
        !llvm::all_of(item, [](char c) { return isDigit(c); }) ||
        item.getAsInteger(10, code) || code < 4000 || code > 4999)
      fail(1147, "invalid number");
  }
}

// Every item of a comma separated value is `<name>` of flags or starts with
// `<name>=` of keys.
static bool isValueList(StringRef value, ArrayRef<StringRef> flags,
                        ArrayRef<StringRef> keys) {
  SmallVector<StringRef, 4> items;
  value.split(items, ',');
  return llvm::all_of(items, [&](StringRef item) {
    return llvm::any_of(
               flags, [&](StringRef f) { return item.equals_insensitive(f); }) ||
           llvm::any_of(keys, [&](StringRef k) {
             return item.size() > k.size() && item.starts_with_insensitive(k);
           });
  });
}

// The value of an option that takes none, or only the listed ones, as
// link.exe 14.51 (probed):
//   LINK : warning LNK4056: extra arguments ignored for option '/ODR:x'
//   LINK : fatal error LNK1117: syntax error in option 'SAFESEH:x'
static void checkOptionValue(COFFLinkerContext &ctx, const opt::Arg *arg) {
  bool ok = true;
  switch (arg->getOption().getID()) {
  default:
    return;
  case OPT_allowbadrvaforfirstsection_opt:
  case OPT_clr_flag_netcore_opt:
  case OPT_clr_flag_noassembly_opt:
  case OPT_kernel_opt:
  case OPT_odr_opt:
  case OPT_show_timing_plus_opt:
    lnkWarn(ctx, 4056,
            "extra arguments ignored for option '/" + optionText(arg) + "'");
    return;
  case OPT_allowisolation_opt:
  case OPT_clr_flag_unmanagedcodecheck_opt:
  case OPT_clr_flag_winmddelaysign_opt:
  case OPT_enclave_opt:
  case OPT_funcoverride_opt:
  case OPT_genpdbfromscratch_opt:
  case OPT_inferasanlibs_opt:
  case OPT_pdbrpc_opt:
  case OPT_safeseh_opt:
  case OPT_show_timing_opt:
  case OPT_sign_flag_delaysign_opt:
  case OPT_tsaware_opt:
    ok = false;
    break;
  case OPT_clr_flag_supportlasterror_opt:
    ok = isValueList(arg->getValue(), {"systemdll"}, {});
    break;
  case OPT_clr_flag_winmd_opt:
    ok = isValueList(arg->getValue(), {"only"}, {});
    break;
  case OPT_dynamicdeopt_opt:
    ok = isValueList(arg->getValue(), {"sync"}, {"suffix="});
    break;
  case OPT_experimental:
    // The only name link.exe 14.51 took of some 190 probed. What follows a
    // comma is LNK4056 (LinkerDriver::linkerMain).
    ok = StringRef(arg->getValue())
             .split(',')
             .first.equals_insensitive("deterministic");
    break;
  case OPT_errorreport:
    ok = isValueList(arg->getValue(), {"none", "prompt", "queue", "send"}, {});
    break;
  case OPT_pgo_flag_genprofile_opt:
  case OPT_pgo_flag_fastgenprofile_opt:
    ok = isValueList(arg->getValue(),
                     {"counter32", "counter64", "exact", "path", "nopath",
                      "trackeh", "notrackeh"},
                     {"memmax=", "memmin=", "pgd="});
    break;
  case OPT_pgo_flag_useprofile_opt:
    ok = isValueList(arg->getValue(), {"aggressive"}, {"pgd="});
    break;
  }
  if (!ok)
    badOptionSyntax(ctx, arg);
}

// Parses a given list of options.
opt::InputArgList ArgParser::parse(ArrayRef<const char *> argv) {
  // Make InputArgList from string vectors.
  unsigned missingIndex;
  unsigned missingCount;

  // We need to get the quoting style for response files before parsing all
  // options so we parse here before and ignore all the options but
  // --rsp-quoting and /lldignoreenv.
  // (This means --rsp-quoting can't be added through %LINK%.)
  opt::InputArgList args =
      ctx.optTable.ParseArgs(argv, missingIndex, missingCount);

  // Expand response files (arguments in the form of @<filename>) and insert
  // flags from %LINK% and %_LINK_%, and then parse the argument again.
  SmallVector<const char *, 256> expandedArgv(argv.data(),
                                              argv.data() + argv.size());
  if (!args.hasArg(OPT_lldignoreenv))
    addLINK(expandedArgv);
  SmallVector<StringRef, 1> responseFiles;
  for (const char *arg : ArrayRef(expandedArgv).drop_front())
    if (arg && arg[0] == '@')
      responseFiles.push_back(arg + 1);
  cl::ExpandResponseFiles(saver(), getQuotingStyle(ctx, args), expandedArgv);
  args = ctx.optTable.ParseArgs(ArrayRef(expandedArgv).drop_front(),
                                missingIndex, missingCount);

  // Expand wildcards in input file names (F148), then parse once more.
  {
    llvm::DenseSet<unsigned> inputs;
    for (opt::Arg *arg : args.filtered(OPT_INPUT))
      if (StringRef(arg->getValue()).find_first_of("*?") != StringRef::npos)
        inputs.insert(arg->getIndex() + 1u);
    if (!inputs.empty()) {
      SmallVector<const char *, 256> globbed;
      for (unsigned i = 0, e = expandedArgv.size(); i != e; ++i)
        if (!inputs.contains(i) ||
            !expandInputWildcard(expandedArgv[i], globbed))
          globbed.push_back(expandedArgv[i]);
      expandedArgv = std::move(globbed);
      args = ctx.optTable.ParseArgs(ArrayRef(expandedArgv).drop_front(),
                                    missingIndex, missingCount);
    }
  }

  bool mingw = args.hasArg(OPT_lldmingw);

  // "/kernel:x" is "/kernel" (LNK4056 below).
  llvm::DenseMap<unsigned, std::string> extraArguments;
  if (!mingw) {
    for (opt::Arg *arg : args) {
      unsigned id = arg->getOption().getID();
      if (id != OPT_INPUT && id != OPT_UNKNOWN)
        continue;
      StringRef text = args.getArgString(arg->getIndex());
      if (text.starts_with("--") ||
          (id == OPT_INPUT && !isSlashOptionArg(text)))
        continue;
      std::string opt = ("/" + text.drop_front()).str();
      if (classifyFlagArgument(opt) != FlagArgument::Ignored ||
          StringRef(opt).ends_with(":"))
        continue;
      expandedArgv[arg->getIndex() + 1u] =
          saver().save(StringRef(opt).split(':').first).data();
      extraArguments[arg->getIndex()] = std::move(opt);
    }
    if (!extraArguments.empty())
      args = ctx.optTable.ParseArgs(ArrayRef(expandedArgv).drop_front(),
                                    missingIndex, missingCount);
  }

  // Print the real command line if response files are expanded.
  if (args.hasArg(OPT_verbose) && argv.size() != expandedArgv.size()) {
    std::string msg = "Command line:";
    for (const char *s : expandedArgv)
      msg += " " + std::string(s);
    Msg(ctx) << msg;
  }

  // Save the command line after response file expansion so we can write it to
  // the PDB if necessary. Mimic MSVC, which skips input files.
  ctx.config.argv = {argv[0]};
  for (opt::Arg *arg : args) {
    if (arg->getOption().getKind() != opt::Option::InputClass) {
      ctx.config.argv.emplace_back(args.getArgString(arg->getIndex()));
    }
  }

  if (missingCount)
    Fatal(ctx) << args.getArgString(missingIndex) << ": missing argument";

  // LOGO-OPENRT: the logo comes first, before any option message (link.exe
  // 14.51, probed: also before LNK1146 for "/OUT:" and the LNK4044 lines).
  // Not with /nologo, --version (lld's own line, tools parse it) or
  // /lldmingw. /nologo also counts from a response file, LINK and _LINK_.
  ctx.config.logo =
      !args.hasArg(OPT_nologo, OPT_dash_dash_version, OPT_lldmingw);
  if (ctx.config.logo) {
    printLogo(ctx, argv[0]);
    for (StringRef path : responseFiles)
      printResponseFile(ctx, path);
  }

  if (!mingw)
    for (opt::Arg *arg : args.filtered(OPT_WX_list, OPT_ignore))
      checkWarningNumbers(ctx, args, arg, argv[0]);
  if (!mingw)
    for (opt::Arg *arg : args.filtered(OPT_ignore)) {
      SmallVector<StringRef, 4> items;
      StringRef(arg->getValue()).split(items, ',');
      for (StringRef item : items) {
        unsigned code = 0;
        if (!item.getAsInteger(10, code))
          ctx.config.ignoredWarnings.push_back(code);
      }
    }

  // CL-MSG-WORDING: link.exe 14.51 rejects every known /option: written with
  // an empty value (/OUT:, /INCLUDE:, /ENTRY:, ...) before doing anything
  // else: LNK1146, exit 1146. (lld-link used to take the empty value, which
  // asserted on /INCLUDE:.) lld's own options keep their meaning of an empty
  // value (-thinlto-remote-compiler:"" = unset).
  for (opt::Arg *arg : args) {
    // The /LINKREPRO options with an empty value (link.exe 14.51, probed).
    // Like /LIBPATH: they are read before /NOLOGO, so the logo shows.
    if (!mingw && arg->getNumValues() == 1 &&
        StringRef(arg->getValue()).empty()) {
      unsigned id = arg->getOption().getID();
      if (id == OPT_gap_p_linkreprotarget)
        continue;
      if ((id == OPT_linkrepro || id == OPT_linkreprofullpathrsp ||
           id == OPT_libpath) &&
          !ctx.config.logo)
        printLogo(ctx, argv[0]);
      if (id == OPT_linkrepro) {
        lnkWarn(ctx, 4046,
                "LINK_REPRO is set to current directory ''; ignored");
        continue;
      }
      if (id == OPT_linkreprofullpathrsp) {
        SmallString<128> cwd;
        sys::fs::current_path(cwd);
        lnkFatal(ctx, 1104, "cannot open file '" + Twine(cwd) + "'");
      }
    }
    StringRef name = arg->getOption().getName();
    if (arg->getOption().getKind() == opt::Option::JoinedClass &&
        name.ends_with(":") &&
        !name.starts_with_insensitive("thinlto") &&
        !name.starts_with_insensitive("lld") &&
        !name.starts_with_insensitive("dtlto") &&
        !name.starts_with_insensitive("mllvm") && arg->getNumValues() == 1 &&
        StringRef(arg->getValue()).empty()) {
      lnkFatal(ctx, 1146,
               Twine("no argument specified with option '") +
                   args.getArgString(arg->getIndex()) + "'");
    }
  }

  // /WX, /WX:NO and /WX:nnnn[,nnnn] as link.exe 14.51 (probed): the last of
  // them sets the mode, the numbers of every /WX:nnnn add up (/WX:NO keeps
  // them). The numbers were checked above (checkWarningNumbers). A warning
  // made an error prints, then LNK1218, exit = its number. MinGW mode keeps
  // lld's /WX (every warning becomes an error, the link goes on).
  for (opt::Arg *arg : args.filtered(OPT_WX, OPT_WX_no, OPT_WX_list)) {
    unsigned id = arg->getOption().getID();
    if (id == OPT_WX) {
      ctx.config.warnAsError = Configuration::WarnAsError::All;
      continue;
    }
    if (id == OPT_WX_no) {
      ctx.config.warnAsError = Configuration::WarnAsError::Off;
      continue;
    }
    ctx.config.warnAsError = Configuration::WarnAsError::Listed;
    SmallVector<StringRef, 4> items;
    StringRef(arg->getValue()).split(items, ',');
    for (StringRef item : items) {
      unsigned code = 0;
      if (!item.getAsInteger(10, code))
        ctx.config.warnAsErrorCodes.push_back(code);
    }
  }
  if (mingw) {
    ctx.e.fatalWarnings =
        ctx.config.warnAsError == Configuration::WarnAsError::All;
    ctx.config.warnAsError = Configuration::WarnAsError::Off;
  }

  if (!mingw)
    for (opt::Arg *arg : args.filtered(OPT_ignore)) {
      SmallVector<StringRef, 8> items;
      StringRef(arg->getValue()).split(items, ',');
      for (StringRef item : items) {
        unsigned code = 0;
        if (!item.getAsInteger(10, code))
          ctx.config.ignoredWarnings.push_back(code);
      }
    }

  handleColorDiagnostics(ctx, args);

  // Unknown options, in command-line order as link.exe 14.51 (probed): "-x",
  // or a "/x" that is not an existing file, is LNK4044 (written with '/'), or
  // LNK1146 (see reportUnknownOption). MinGW mode and lld's own "--x" spelling
  // keep lld's warning.
  for (opt::Arg *arg : args) {
    unsigned id = arg->getOption().getID();
    if (auto it = extraArguments.find(arg->getIndex());
        it != extraArguments.end()) {
      lnkWarn(ctx, 4056,
              "extra arguments ignored for option '" + it->second + "'");
      continue;
    }
    if (!mingw) {
      checkOptionWords(ctx, arg);
      warnOptionValue(ctx, arg);
    }
    if (id == OPT_INPUT) {
      if (isSlashOptionArg(arg->getValue()))
        reportUnknownOption(ctx, arg->getValue());
      continue;
    }
    // LNK4315 for /DEBUG:FASTLINK, in order with LNK4044 (link.exe 14.51,
    // probed). link.exe's text ends with a sentence naming its vendor's IDE
    // release; lld-link leaves that sentence out.
    if (id == OPT_debug_opt && !mingw) {
      SmallVector<StringRef, 2> vec;
      StringRef(arg->getValue()).split(vec, ',');
      if (llvm::any_of(vec, [](StringRef s) {
            return s.equals_insensitive("fastlink");
          }))
        lnkWarn(ctx, 4315,
                "/DEBUG:FASTLINK is no longer supported. Using /DEBUG:FULL "
                "instead.");
      continue;
    }
    // link.exe has no /ERRORLIMIT: any value is LNK4044 (an empty one is
    // LNK1146 above).
    if (id == OPT_errorlimit && !mingw) {
      lnkWarn(ctx, 4044,
              Twine("unrecognized option '/") +
                  StringRef(args.getArgString(arg->getIndex())).drop_front() +
                  "'; ignored");
      continue;
    }
    if (id != OPT_UNKNOWN) {
      if (!mingw)
        checkOptionValue(ctx, arg);
      continue;
    }
    std::string spelling = arg->getAsString(args);
    if (!mingw && !StringRef(spelling).starts_with("--")) {
      reportUnknownOption(ctx, saver().save("/" + spelling.substr(1)));
      continue;
    }
    std::string nearest;
    if (ctx.optTable.findNearest(spelling, nearest) > 1)
      Warn(ctx) << "ignoring unknown argument '" << spelling << "'";
    else
      Warn(ctx) << "ignoring unknown argument '" << spelling
                << "', did you mean '" << nearest << "'";
  }

  if (!mingw)
    checkOptionsRead(ctx, args);

  if (args.hasArg(OPT_link))
    Warn(ctx) << "ignoring /link, did you pass it multiple times?";

  if (args.hasArg(OPT_lib))
    Warn(ctx) << "ignoring /lib since it's not the first argument";

  return args;
}

// Tokenizes and parses a given string as command line in .drective section.
ParsedDirectives ArgParser::parseDirectives(StringRef s) {
  ParsedDirectives result;
  SmallVector<const char *, 16> rest;

  // lib.exe starts the .drectve of a .exp with a UTF-8 BOM.
  s.consume_front("\xEF\xBB\xBF");

  // Handle /EXPORT and /INCLUDE in a fast path. These directives can appear for
  // potentially every symbol in the object, so they must be handled quickly.
  SmallVector<StringRef, 16> tokens;
  cl::TokenizeWindowsCommandLineNoCopy(s, saver(), tokens);
  for (StringRef tok : tokens) {
    if (tok.starts_with_insensitive("/export:") ||
        tok.starts_with_insensitive("-export:"))
      result.exports.push_back(tok.substr(strlen("/export:")));
    else if (tok.starts_with_insensitive("/include:") ||
             tok.starts_with_insensitive("-include:"))
      result.includes.push_back(tok.substr(strlen("/include:")));
    else if (tok.starts_with_insensitive("/exclude-symbols:") ||
             tok.starts_with_insensitive("-exclude-symbols:"))
      result.excludes.push_back(tok.substr(strlen("/exclude-symbols:")));
    else {
      // Copy substrings that are not valid C strings. The tokenizer may have
      // already copied quoted arguments for us, so those do not need to be
      // copied again.
      bool HasNul = tok.end() != s.end() && tok.data()[tok.size()] == '\0';
      rest.push_back(HasNul ? tok.data() : saver().save(tok).data());
    }
  }

  // Make InputArgList from unparsed string vectors.
  unsigned missingIndex;
  unsigned missingCount;

  result.args = ctx.optTable.ParseArgs(rest, missingIndex, missingCount);

  if (missingCount)
    Fatal(ctx) << result.args.getArgString(missingIndex)
               << ": missing argument";
  for (auto *arg : result.args.filtered(OPT_UNKNOWN))
    Warn(ctx) << "ignoring unknown argument: " << arg->getAsString(result.args);
  return result;
}

// link.exe has an interesting feature. If LINK or _LINK_ environment
// variables exist, their contents are handled as command line strings.
// So you can pass extra arguments using them.
// Order as link.exe: LINK, then the command line, then _LINK_ (last one wins).
void ArgParser::addLINK(SmallVector<const char *, 256> &argv) {
  // Concatenate LINK env and command line arguments, and then parse them.
  if (std::optional<std::string> s = Process::GetEnv("LINK")) {
    std::vector<const char *> v = tokenize(*s);
    argv.insert(std::next(argv.begin()), v.begin(), v.end());
  }
  if (std::optional<std::string> s = Process::GetEnv("_LINK_")) {
    std::vector<const char *> v = tokenize(*s);
    argv.append(v.begin(), v.end());
  }
}

std::vector<const char *> ArgParser::tokenize(StringRef s) {
  SmallVector<const char *, 16> tokens;
  cl::TokenizeWindowsCommandLine(s, saver(), tokens);
  return std::vector<const char *>(tokens.begin(), tokens.end());
}

void LinkerDriver::printHelp(const char *argv0) {
  // LOGO-OPENRT: the logo printed before (linkerMain) is the header of /?, as
  // in link.exe; the "OVERVIEW:" line is left out, the option list stays.
  std::string help;
  raw_string_ostream os(help);
  std::string usage = std::string(argv0) + " [options] file...";
  ctx.optTable.printHelp(os, usage.c_str(), "LLVM Linker", false);
  StringRef text(help);
  if (text.consume_front("OVERVIEW: "))
    text = text.split("\n\n").second;
  // B18: link.exe writes /? with CRLF line ends (14.51, stdout).
  CRLFOStream out(ctx.e.outs());
  out << text;
}

} // namespace coff
} // namespace lld
