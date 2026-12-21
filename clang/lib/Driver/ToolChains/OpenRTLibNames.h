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

/// The name the driver records for Lib: the table name, or what the libmap of
/// the openrt layout around the driver maps it to.
inline std::string defaultLibName(const ToolChain &TC, DefaultLib Lib) {
  std::string Name = defaultLibTableName(Lib);
  std::optional<llvm::OpenRTLayout> L =
      llvm::findOpenRTLayout(TC.getVFS(), TC.getDriver().Dir);
  if (!L || L->LibMap.empty())
    return Name;
  llvm::StringMap<std::string> Map;
  if (!llvm::readOpenRTLibMap(TC.getVFS(), L->LibMap, Map))
    return Name;
  auto It = Map.find(Name);
  if (It == Map.end())
    return Name;
  return It->second;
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
