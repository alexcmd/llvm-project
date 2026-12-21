//===--- OpenRTLibNames.h - Default-lib names of the openrt runtime --------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// LIBNAME-OPENRT: the library names the driver itself asks for on the MSVC
// target (the C runtime flavour from /MD /MDd /MT /MTd, the old-names
// library and the ASan report hook library of each flavour). One table, openrt
// names only. An install whose manifest.json names a libmap can map these names
// onto other files (the same data lld-link applies to library names in objects
// and on the command line).
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_LIB_DRIVER_TOOLCHAINS_OPENRTLIBNAMES_H
#define LLVM_CLANG_LIB_DRIVER_TOOLCHAINS_OPENRTLIBNAMES_H

#include "clang/Driver/Driver.h"
#include "clang/Driver/ToolChain.h"
#include "clang/Options/Options.h"
#include "llvm/ADT/StringSwitch.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/Option/ArgList.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/Path.h"
#include "llvm/WindowsDriver/MSVCPaths.h"
#include <string>

namespace clang {
namespace driver {
namespace openrt {

enum class DefaultLib {
  RuntimeMD,
  RuntimeMDd,
  RuntimeMT,
  RuntimeMTd,
  OldNames,
  AsanReportMD,
  AsanReportMDd,
  AsanReportMT,
  AsanReportMTd
};

struct DefaultLibName {
  DefaultLib Lib;
  const char *Name;
};

inline constexpr DefaultLibName DefaultLibNames[] = {
    {DefaultLib::RuntimeMD, "openruntime_md"},
    {DefaultLib::RuntimeMDd, "openruntime_mdd"},
    {DefaultLib::RuntimeMT, "openruntime_mt"},
    {DefaultLib::RuntimeMTd, "openruntime_mtd"},
    {DefaultLib::OldNames, "openoldnames"},
    {DefaultLib::AsanReportMD, "openasan_report_md"},
    {DefaultLib::AsanReportMDd, "openasan_report_mdd"},
    {DefaultLib::AsanReportMT, "openasan_report_mt"},
    {DefaultLib::AsanReportMTd, "openasan_report_mtd"},
};

/// The table name of Lib.
inline const char *defaultLibTableName(DefaultLib Lib) {
  for (const DefaultLibName &E : DefaultLibNames)
    if (E.Lib == Lib)
      return E.Name;
  return "";
}

/// FOREIGN-TOOLSET (F227): the arguments name a VC toolset (/vctoolsdir,
/// /winsysroot; from the command line or a config file) whose include
/// directory is not the one of the openrt layout L around the driver (same
/// directory by file identity, else by spelling). The layout's names (header
/// overlay, libmap) then keep out of that toolset's way: it was asked for
/// explicitly, and cl uses what it is given. An install's own clang-cl.cfg
/// names the install itself, which is not foreign.
inline bool isForeignToolset(const ToolChain &TC,
                             const llvm::opt::ArgList &Args,
                             const llvm::OpenRTLayout &L) {
  using namespace clang::options;
  std::optional<llvm::StringRef> Dir, Ver, SysRoot;
  if (const llvm::opt::Arg *A = Args.getLastArg(OPT__SLASH_vctoolsdir))
    Dir = A->getValue();
  if (const llvm::opt::Arg *A = Args.getLastArg(OPT__SLASH_vctoolsversion))
    Ver = A->getValue();
  if (const llvm::opt::Arg *A = Args.getLastArg(OPT__SLASH_winsysroot))
    SysRoot = A->getValue();
  std::string Path;
  llvm::ToolsetLayout Layout;
  if (!llvm::findVCToolChainViaCommandLine(TC.getVFS(), Dir, Ver, SysRoot,
                                           Path, Layout))
    return false;
  llvm::SmallString<256> Mine(Path), Ours(L.Root);
  llvm::sys::path::append(Mine, "include");
  llvm::sys::path::append(Ours, "include");
  bool Same = false;
  if (!llvm::sys::fs::equivalent(Mine, Ours, Same))
    return !Same;
  for (llvm::SmallString<256> *P : {&Mine, &Ours}) {
    llvm::sys::path::native(*P);
    llvm::sys::path::remove_dots(*P, /*remove_dot_dot=*/true);
  }
  return !Mine.str().equals_insensitive(Ours.str());
}

/// The name the driver records for Lib: the table name, or what the libmap of
/// the openrt layout around the driver maps it to. Two map directions exist:
/// a dev install's map is keyed by the table name and gives the name on %LIB%
/// (openruntime_md -> msvcrt), used as is with any toolset; a payload's map is
/// keyed by the toolset's names and gives the install's files (msvcrt ->
/// openruntime_md.lib). With a foreign toolset (isForeignToolset) the payload
/// map is read backwards: the name it maps onto the table name's file, which
/// is that toolset's own name for the library (the smallest such name; none:
/// the table name). DEVMAP-FOREIGN (p0317 r8): a dev install building an
/// openrt sysroot names that sysroot with /vctoolsdir (foreign) and must still
/// get the %LIB% names of its map, else LNK1181 openruntime_md.lib.
inline std::string defaultLibName(const ToolChain &TC,
                                  const llvm::opt::ArgList &Args,
                                  DefaultLib Lib) {
  std::string Name = defaultLibTableName(Lib);
  std::optional<llvm::OpenRTLayout> L =
      llvm::findOpenRTLayout(TC.getVFS(), TC.getDriver().Dir);
  if (!L || L->LibMap.empty())
    return Name;
  llvm::StringMap<std::string> Map;
  if (!llvm::readOpenRTLibMap(TC.getVFS(), L->LibMap, Map))
    return Name;
  auto It = Map.find(Name);
  if (It != Map.end())
    return It->second;
  if (!isForeignToolset(TC, Args, *L))
    return Name;
  std::string Own;
  for (const auto &E : Map) {
    llvm::StringRef To = E.getValue();
    To.consume_back_insensitive(".lib");
    if (To.equals_insensitive(Name) && (Own.empty() || E.getKey() < Own))
      Own = E.getKey().str();
  }
  return Own.empty() ? Name : Own;
}

/// SANITIZER-CRT: the C runtime flavour of the compilation as cl names its
/// per-runtime libraries (clang_rt.fuzzer_<flavour>-<arch>.lib): "MT", "MTd",
/// "MD" or "MDd". The same choice as the --dependent-lib of the C runtime:
/// the last /M option, -fms-runtime-lib=, /LDd implying MTd, MT by default.
inline const char *msvcCrtFlavour(const llvm::opt::ArgList &Args) {
  using namespace clang::options;
  unsigned ID = OPT__SLASH_MT;
  if (Args.hasArg(OPT__SLASH_LDd))
    ID = OPT__SLASH_MTd;
  if (llvm::opt::Arg *A = Args.getLastArg(OPT__SLASH_M_Group))
    ID = A->getOption().getID();
  if (llvm::opt::Arg *A = Args.getLastArg(OPT_fms_runtime_lib_EQ))
    ID = llvm::StringSwitch<unsigned>(A->getValue())
             .Case("static", OPT__SLASH_MT)
             .Case("static_dbg", OPT__SLASH_MTd)
             .Case("dll", OPT__SLASH_MD)
             .Case("dll_dbg", OPT__SLASH_MDd)
             .Default(OPT__SLASH_MT);
  if (ID == OPT__SLASH_MD)
    return "MD";
  if (ID == OPT__SLASH_MDd)
    return "MDd";
  if (ID == OPT__SLASH_MTd)
    return "MTd";
  return "MT";
}

} // namespace openrt
} // namespace driver
} // namespace clang

#endif
