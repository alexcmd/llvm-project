//===-- CodePageSupport.h - Code pages of resource scripts ------*- C++-*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// openrt RC-STRING-CHARS: what rc.exe does with the code page of a script:
// the lead bytes of double-byte pages (a lead byte takes the next byte, even
// a quote) and writing a character in a code page with best fit.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_TOOLS_LLVMRC_CODEPAGESUPPORT_H
#define LLVM_TOOLS_LLVMRC_CODEPAGESUPPORT_H

#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Support/ConvertUTF.h"

#include <optional>
#include <string>
#include <utility>

namespace llvm {
namespace rc {

/// The host can read \p CodePage ("IsValidCodePage"; 1252, 65001 and the pages
/// llvm converts on a host that is not Windows).
bool isValidCodePage(uint32_t CodePage);

/// Appends \p Bytes read in \p CodePage, as Windows reads it: an invalid
/// double-byte pair is one substitute character, invalid UTF-8 U+FFFD. False
/// for a page that is not read (65000, 54936, ..., as rc.exe).
bool decodeToUtf16(int CodePage, StringRef Bytes, SmallVectorImpl<UTF16> &Out);
/// The same, as UTF-8.
bool decodeToUtf8(int CodePage, StringRef Bytes, std::string &Out);

/// UTF-8 in which an unpaired surrogate is three bytes, from and to UTF-16.
void utf16ToUtf8(ArrayRef<UTF16> Units, std::string &Out);
void utf8ToUtf16(StringRef Text, SmallVectorImpl<UTF16> &Out);

/// The digit (as rc.exe takes it) in front of \p Text, UTF-8: its value and,
/// in \p Length, its bytes; none is -1. A character past ASCII that is a digit
/// for Windows counts as its distance from "0", as any other one.
int rcDigit(StringRef Text, size_t &Length);

/// The text is UTF-16 (little endian) for rc.exe, with a mark or not
/// (observed: what IsTextUnicode says of the first 250 bytes).
bool isUtf16Text(StringRef Bytes);
/// The text (without its mark) of one that is.
std::string utf16BytesToUtf8(StringRef Bytes);

/// The language id of a locale name ("de-DE", /ln), 0 for a bad one (and on a
/// host that is not Windows).
unsigned languageOfLocale(StringRef Name);

/// Which file a name is: the same for hard links of a file (the unique id of
/// the support library has the path in it on Windows).
using FileIdentity = std::pair<uint64_t, uint64_t>;
std::optional<FileIdentity> fileIdentity(StringRef Name);
/// A hidden or system file, which rc.exe does not write over.
bool isHiddenFile(StringRef Name);

/// The command line as it is, on Windows (else empty).
std::string windowsCommandLine();

/// Appends code point \p C written in \p CodePage with best fit, as rc.exe
/// writes a narrow string ('?' where there is none). 1252 and 65001 are the
/// same on every host; other pages use the Windows API on a Windows host and
/// llvm's conversion without best fit elsewhere. False when the page cannot be
/// written on this host.
bool encodeBestFit(int CodePage, uint32_t C, SmallVectorImpl<char> &Out);

} // namespace rc
} // namespace llvm

#endif
