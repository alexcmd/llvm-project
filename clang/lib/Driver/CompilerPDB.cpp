//===--- CompilerPDB.cpp - The compiler PDB of clang-cl /Zi ---------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// CL-COMPILER-PDB: cl /Zi puts the types of the objects into a program
// database, and build systems expect that file as an output. Our objects carry
// their whole debug information, so nothing refers to the file; it only has to
// exist, be valid (cl and link open an existing one) and be up to date.
//
//===----------------------------------------------------------------------===//

#include "CompilerPDB.h"
#include "clang/Options/Options.h"
#include "llvm/ADT/ScopeExit.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/DebugInfo/CodeView/GUID.h"
#include "llvm/DebugInfo/MSF/MSFBuilder.h"
#include "llvm/DebugInfo/MSF/MSFCommon.h"
#include "llvm/DebugInfo/PDB/Native/InfoStreamBuilder.h"
#include "llvm/DebugInfo/PDB/Native/PDBFileBuilder.h"
#include "llvm/DebugInfo/PDB/Native/PDBStringTableBuilder.h"
#include "llvm/DebugInfo/PDB/Native/RawConstants.h"
#include "llvm/DebugInfo/PDB/Native/TpiStreamBuilder.h"
#include "llvm/Option/ArgList.h"
#include "llvm/Support/Allocator.h"
#include "llvm/Support/Error.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/Process.h"
#include <chrono>
#include <cstring>
#include <thread>

using namespace clang;
using namespace clang::driver;
namespace fs = llvm::sys::fs;
namespace path = llvm::sys::path;

std::string driver::getCLCompilerPDBName(const llvm::opt::ArgList &Args) {
  const llvm::opt::Arg *G = Args.getLastArg(options::OPT_g_Group);
  if (!G || G->getOption().matches(options::OPT_g0))
    return "";
  bool WantsPDB = false;
  for (const llvm::opt::Arg *A = Args.getLastArg(options::OPT_g_Flag);
       A && !WantsPDB; A = A->getAlias())
    WantsPDB = A->getOption().getID() == options::OPT__SLASH_Zi ||
               A->getOption().getID() == options::OPT__SLASH_ZI;
  if (!WantsPDB)
    return "";

  // cl 19.51 (observed): a name that ends in a separator is a directory, also
  // '/'; ".pdb" is added to a name without any extension, also if a directory
  // of that name exists.
  SmallString<128> Name(Args.getLastArgValue(options::OPT__SLASH_Fd));
  if (Name.empty() || path::is_separator(Name.back()))
    Name += "vc140.pdb";
  else if (!path::has_extension(Name))
    Name += ".pdb";
  return std::string(Name);
}

std::string driver::getCLCompilerIDBName(const llvm::opt::ArgList &Args) {
  const llvm::opt::Arg *G = Args.getLastArg(options::OPT_g_Flag);
  bool IsZI = false;
  for (const llvm::opt::Arg *A = G; A && !IsZI; A = A->getAlias())
    IsZI = A->getOption().getID() == options::OPT__SLASH_ZI;
  if (!IsZI)
    return "";
  SmallString<128> Name(getCLCompilerPDBName(Args));
  if (Name.empty())
    return "";
  path::replace_extension(Name, "idb");
  return std::string(Name);
}

/// Write a program database without types. Always the same bytes, with or
/// without /Brepro: nothing looks for this file by its GUID. commit() writes to
/// a temporary file and renames it.
static llvm::Error createCompilerPDB(StringRef Path) {
  llvm::BumpPtrAllocator Allocator;
  llvm::pdb::PDBFileBuilder Builder(Allocator);
  if (llvm::Error E = Builder.initialize(/*BlockSize=*/4096))
    return E;
  for (uint32_t I = 0; I < llvm::pdb::kSpecialStreamCount; ++I)
    if (llvm::Error E = Builder.getMsfBuilder().addStream(0).takeError())
      return E;

  llvm::codeview::GUID Guid;
  static_assert(sizeof(Guid.Guid) == 16);
  std::memcpy(Guid.Guid, "openrt types pdb", sizeof(Guid.Guid));
  llvm::pdb::InfoStreamBuilder &Info = Builder.getInfoBuilder();
  Info.setVersion(llvm::pdb::PdbImplVC70);
  Info.setSignature(1);
  Info.setAge(1);
  Info.setGuid(Guid);
  Info.addFeature(llvm::pdb::PdbRaw_FeatureSig::VC140);
  Builder.getTpiBuilder().setVersionHeader(llvm::pdb::PdbTpiV80);
  Builder.getIpiBuilder().setVersionHeader(llvm::pdb::PdbTpiV80);
  Builder.getStringTableBuilder();

  llvm::codeview::GUID Ignored;
  return Builder.commit(Path, &Ignored);
}

bool driver::updateCLCompilerPDB(StringRef Path) {
  fs::file_status Status;
  fs::status(Path, Status);
  if (Status.type() == fs::file_type::file_not_found) {
    // The directory part is checked first: a missing one is the usual error.
    if (!fs::is_directory(path::parent_path(Path)))
      return false;
    // Another compiler may be faster, and while it replaces the file there may
    // be none for a moment.
    for (unsigned Try = 0; Try != 10; ++Try) {
      if (Try)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
      llvm::Error E = createCompilerPDB(Path);
      if (!E)
        return true;
      llvm::consumeError(std::move(E));
      if (fs::exists(Path))
        return true;
    }
    return false;
  }
  if (Status.type() == fs::file_type::directory_file)
    return false;
  // Not a device, and not a file whose state is unknown (in use).
  if (Status.type() != fs::file_type::regular_file)
    return true;

  int FD;
  if (fs::openFileForReadWrite(Path, FD, fs::CD_OpenExisting, fs::OF_None))
    // Windows reports a sharing violation and a read-only file alike.
    return !fs::access(Path, fs::AccessMode::Write);
  llvm::scope_exit Close(
      [&] { llvm::sys::Process::SafelyCloseFileDescriptor(FD); });

  char Magic[sizeof(llvm::msf::Magic)];
  llvm::Expected<size_t> Read =
      fs::readNativeFile(fs::convertFDToNativeFile(FD), Magic);
  if (!Read) {
    // A range another process has locked.
    llvm::consumeError(Read.takeError());
    return true;
  }
  if (*Read != sizeof(Magic) ||
      std::memcmp(Magic, llvm::msf::Magic, sizeof(Magic)) != 0)
    return false;
  (void)fs::setLastAccessAndModificationTime(FD,
                                             std::chrono::system_clock::now());
  return true;
}
