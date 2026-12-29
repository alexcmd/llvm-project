//===-- WindowsManifestMerger.h ---------------------------------*- C++-*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===---------------------------------------------------------------------===//
//
// This file provides a utility for merging Microsoft .manifest files.  These
// files are xml documents which contain meta-information about applications,
// such as whether or not admin access is required, system compatibility,
// versions, etc.  Part of the linking process of an executable may require
// merging several of these .manifest files using a tree-merge following
// specific rules.  Unfortunately, these rules are not documented well
// anywhere.  However, a careful investigation of the behavior of the original
// Microsoft Manifest Tool (mt.exe) revealed the rules of this merge.  As the
// saying goes, code is the best documentation, so please look below if you are
// interested in the exact merging requirements.
//
// Ref:
// https://msdn.microsoft.com/en-us/library/windows/desktop/aa374191(v=vs.85).aspx
//
//===---------------------------------------------------------------------===//

#ifndef LLVM_WINDOWSMANIFEST_WINDOWSMANIFESTMERGER_H
#define LLVM_WINDOWSMANIFEST_WINDOWSMANIFESTMERGER_H

#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Support/Compiler.h"
#include "llvm/Support/Error.h"
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace llvm {

class MemoryBuffer;
class MemoryBufferRef;

namespace windows_manifest {

LLVM_ABI bool isAvailable();

class LLVM_ABI WindowsManifestError
    : public ErrorInfo<WindowsManifestError, ECError> {
public:
  static char ID;
  WindowsManifestError(const Twine &Msg);
  void log(raw_ostream &OS) const override;

private:
  std::string Msg;
};

/// A manifest that is empty or no XML.
class LLVM_ABI WindowsManifestParseError
    : public ErrorInfo<WindowsManifestParseError, WindowsManifestError> {
public:
  static char ID;
  WindowsManifestParseError(const Twine &Msg);
};

/// An attribute that two manifests give different values, or that only one of
/// them has where both must.
class LLVM_ABI WindowsManifestAttributeError
    : public ErrorInfo<WindowsManifestAttributeError, WindowsManifestError> {
public:
  static char ID;
  WindowsManifestAttributeError(const Twine &Msg, StringRef Attribute,
                                bool IsMissing = false);
  StringRef getAttribute() const { return Attribute; }
  bool isMissing() const { return IsMissing; }

private:
  std::string Attribute;
  bool IsMissing;
};

/// A <file> element of a manifest.
struct ManifestFile {
  std::optional<std::string> Name, Hash, HashAlgorithm;
};

class WindowsManifestMerger {
public:
  LLVM_ABI WindowsManifestMerger();
  LLVM_ABI ~WindowsManifestMerger();
  LLVM_ABI Error merge(MemoryBufferRef Manifest);

  // The functions up to getMergedManifest work on what was merged so far.

  /// Merges an <assemblyIdentity> with these attributes (names and values):
  /// it becomes the first element, or the one that is there has to have the
  /// same attributes. Without a manifest it makes one.
  LLVM_ABI Error
  mergeIdentity(ArrayRef<std::pair<std::string, std::string>> Attributes);

  /// The <file> elements of the assembly, in order.
  LLVM_ABI std::vector<ManifestFile> getFiles();

  /// Sets the SHA-1 hash of the file with this index: the attributes hash and
  /// hashalg, and the asm.v2 hash element.
  LLVM_ABI void setFileHash(size_t Index, StringRef Hex, StringRef Base64);

  /// Puts the attributes of every element in the order of canonical XML.
  LLVM_ABI void sortAttributes();

  // Returns vector containing merged xml manifest, or uninitialized vector for
  // empty manifest.
  LLVM_ABI std::unique_ptr<MemoryBuffer> getMergedManifest();

private:
  class WindowsManifestMergerImpl;
  std::unique_ptr<WindowsManifestMergerImpl> Impl;
};

} // namespace windows_manifest
} // namespace llvm
#endif
