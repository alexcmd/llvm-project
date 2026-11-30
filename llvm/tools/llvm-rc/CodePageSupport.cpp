//===-- CodePageSupport.cpp - Code pages of resource scripts ----*- C++-*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "CodePageSupport.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/ADT/Twine.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/TextEncoding.h"
#include <algorithm>
#include <iterator>

#ifdef _WIN32
#include "llvm/Support/Windows/WindowsSupport.h"
#endif

using namespace llvm;

namespace {
#include "BestFit1252.inc"

// 1252 as Windows reads it (0x81, 0x8D, 0x8F, 0x90, 0x9D stand for
// themselves).
const uint16_t CP1252High[32] = {
    0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
    0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
    0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
    0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178};
} // namespace

// openrt RC-STRING-CHARS: UTF-8 read as Windows reads it
// (MultiByteToWideChar(65001)): an invalid byte, or the longest invalid start
// of a sequence, is U+FFFD (observed, rc.exe /c65001: RCDATA "\xC6\x41" is
// EF BF BD 41).
[[maybe_unused]] static void decodeUtf8Lenient(StringRef In,
                                               SmallVectorImpl<UTF16> &Out) {
  auto Push = [&](uint32_t C) {
    if (C >= 0x10000) {
      Out.push_back(0xD800 + ((C - 0x10000) >> 10));
      Out.push_back(0xDC00 + ((C - 0x10000) & 0x3FF));
    } else {
      Out.push_back(C);
    }
  };
  size_t I = 0, N = In.size();
  while (I < N) {
    uint8_t B = In[I];
    if (B < 0x80) {
      Out.push_back(B);
      ++I;
      continue;
    }
    unsigned Len;
    uint32_t C;
    uint8_t Lo = 0x80, Hi = 0xBF;
    if (B >= 0xC2 && B <= 0xDF) {
      Len = 2;
      C = B & 0x1F;
    } else if (B >= 0xE0 && B <= 0xEF) {
      Len = 3;
      C = B & 0x0F;
      if (B == 0xE0)
        Lo = 0xA0;
      if (B == 0xED)
        Hi = 0x9F;
    } else if (B >= 0xF0 && B <= 0xF4) {
      Len = 4;
      C = B & 0x07;
      if (B == 0xF0)
        Lo = 0x90;
      if (B == 0xF4)
        Hi = 0x8F;
    } else {
      Out.push_back(0xFFFD);
      ++I;
      continue;
    }
    size_t J = 1;
    for (; J < Len && I + J < N; ++J) {
      uint8_t T = In[I + J];
      if (T < (J == 1 ? Lo : 0x80) || T > (J == 1 ? Hi : 0xBF))
        break;
      C = (C << 6) | (T & 0x3F);
    }
    if (J == Len) {
      Push(C);
      I += Len;
    } else {
      Out.push_back(0xFFFD);
      I += J;
    }
  }
}

bool rc::isValidCodePage(uint32_t CodePage) {
  if (CodePage == 1252 || CodePage == 65001)
    return true;
#ifdef _WIN32
  return ::IsValidCodePage(CodePage);
#else
  return bool(
      TextEncodingConverter::create(("." + Twine(CodePage)).str(), "UTF-8"));
#endif
}

bool rc::decodeToUtf16(int CodePage, StringRef Bytes,
                       SmallVectorImpl<UTF16> &Out) {
#ifndef _WIN32
  if (CodePage == 65001) {
    decodeUtf8Lenient(Bytes, Out);
    return true;
  }
#endif
  if (CodePage == 1252) {
    for (uint8_t B : Bytes.bytes())
      Out.push_back(B >= 0x80 && B <= 0x9F ? CP1252High[B - 0x80] : B);
    return true;
  }
#ifdef _WIN32
  // rc.exe asks for composed characters, so the pages that do not take the
  // flag are not read (observed, RC22105).
  DWORD Flags = CodePage == 65001 ? 0 : MB_PRECOMPOSED;
  if (Bytes.empty())
    return ::MultiByteToWideChar(CodePage, Flags, "a", 1, nullptr, 0) != 0;
  size_t Size = Out.size();
  int N = ::MultiByteToWideChar(CodePage, Flags, Bytes.data(),
                                int(Bytes.size()), nullptr, 0);
  if (N <= 0)
    return false;
  Out.resize(Size + N);
  return ::MultiByteToWideChar(CodePage, Flags, Bytes.data(), int(Bytes.size()),
                               reinterpret_cast<wchar_t *>(&Out[Size]), N) == N;
#else
  if (llvm::all_of(Bytes, [](char C) { return uint8_t(C) < 0x80; })) {
    Out.append(Bytes.bytes_begin(), Bytes.bytes_end());
    return true;
  }
  auto Conv =
      TextEncodingConverter::create(("." + Twine(CodePage)).str(), "UTF-8");
  SmallString<128> Text;
  if (!Conv || Conv->convert(Bytes, Text))
    return false;
  decodeUtf8Lenient(Text, Out);
  return true;
#endif
}

bool rc::decodeToUtf8(int CodePage, StringRef Bytes, std::string &Out) {
  if (CodePage == 1252 || CodePage == 65001)
    if (llvm::all_of(Bytes, [](char C) { return uint8_t(C) < 0x80; })) {
      Out += Bytes;
      return true;
    }
  SmallVector<UTF16, 256> Units;
  if (!decodeToUtf16(CodePage, Bytes, Units))
    return false;
  utf16ToUtf8(Units, Out);
  return true;
}

void rc::utf16ToUtf8(ArrayRef<UTF16> Units, std::string &Out) {
  for (size_t I = 0; I < Units.size(); ++I) {
    uint32_t C = Units[I];
    if (C >= 0xD800 && C <= 0xDBFF && I + 1 < Units.size() &&
        Units[I + 1] >= 0xDC00 && Units[I + 1] <= 0xDFFF)
      C = 0x10000 + ((C - 0xD800) << 10) + (Units[++I] - 0xDC00);
    if (C < 0x80) {
      Out.push_back(char(C));
      continue;
    }
    unsigned Trail = C < 0x800 ? 1 : C < 0x10000 ? 2 : 3;
    Out.push_back(char((0xFF00 >> (Trail + 1)) | (C >> (6 * Trail))));
    while (Trail--)
      Out.push_back(char(0x80 | ((C >> (6 * Trail)) & 0x3F)));
  }
}

void rc::utf8ToUtf16(StringRef Text, SmallVectorImpl<UTF16> &Out) {
  for (size_t I = 0; I < Text.size();) {
    uint8_t B = Text[I++];
    unsigned Trail = B < 0xC0 ? 0 : B < 0xE0 ? 1 : B < 0xF0 ? 2 : 3;
    uint32_t C = Trail ? B & (0x3F >> Trail) : B;
    for (; Trail && I < Text.size() && (Text[I] & 0xC0) == 0x80; --Trail)
      C = C << 6 | (Text[I++] & 0x3F);
    if (C >= 0x10000) {
      Out.push_back(0xD800 + ((C - 0x10000) >> 10));
      Out.push_back(0xDC00 + ((C - 0x10000) & 0x3FF));
    } else {
      Out.push_back(C);
    }
  }
}

int rc::rcDigit(StringRef Text, size_t &Length) {
  Length = 1;
  if (Text.empty())
    return -1;
  if (uint8_t(Text[0]) < 0x80)
    return isDigit(Text[0]) ? Text[0] - '0' : -1;
#ifdef _WIN32
  while (Length < Text.size() && (Text[Length] & 0xC0) == 0x80)
    ++Length;
  SmallVector<UTF16, 2> Units;
  utf8ToUtf16(Text.take_front(Length), Units);
  WORD Type = 0;
  if (Units.size() == 1 &&
      ::GetStringTypeW(CT_CTYPE1, reinterpret_cast<wchar_t *>(Units.data()), 1,
                       &Type) &&
      (Type & C1_DIGIT))
    return int(Units[0]) - '0';
#endif
  return -1;
}

bool rc::isUtf16Text(StringRef Bytes) {
  // Only the first bytes are looked at.
  Bytes = Bytes.take_front(250);
#ifdef _WIN32
  return ::IsTextUnicode(Bytes.data(), int(Bytes.size()), nullptr);
#else
  // About that: an even number of bytes, no null character; a mark, or ASCII
  // in front.
  bool HasMark = Bytes.starts_with("\xff\xfe");
  if (Bytes.size() % 2 ||
      (!HasMark && (Bytes.size() < 4 || Bytes[0] == 0 || Bytes[1] != 0)))
    return false;
  bool HasHigh = HasMark;
  for (size_t I = 0; I < Bytes.size(); I += 2) {
    if (!Bytes[I] && !Bytes[I + 1])
      return false;
    HasHigh |= !Bytes[I + 1];
  }
  return HasHigh;
#endif
}

unsigned rc::languageOfLocale(StringRef Name) {
#ifdef _WIN32
  SmallVector<UTF16, 32> Wide;
  utf8ToUtf16(Name, Wide);
  Wide.push_back(0);
  // Also for a language alone ("de" is 0007).
  return ::LocaleNameToLCID(reinterpret_cast<const wchar_t *>(Wide.data()),
                            LOCALE_ALLOW_NEUTRAL_NAMES) &
         0xFFFF;
#else
  return 0;
#endif
}

std::optional<rc::FileIdentity> rc::fileIdentity(StringRef Name) {
#ifdef _WIN32
  SmallVector<wchar_t, 128> Wide;
  if (sys::windows::widenPath(Name, Wide))
    return std::nullopt;
  HANDLE File = ::CreateFileW(
      Wide.data(), FILE_READ_ATTRIBUTES,
      FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
      OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
  if (File == INVALID_HANDLE_VALUE)
    return std::nullopt;
  BY_HANDLE_FILE_INFORMATION Info;
  std::optional<FileIdentity> Result;
  if (::GetFileInformationByHandle(File, &Info))
    Result =
        FileIdentity(Info.dwVolumeSerialNumber,
                     uint64_t(Info.nFileIndexHigh) << 32 | Info.nFileIndexLow);
  ::CloseHandle(File);
  return Result;
#else
  sys::fs::UniqueID Id;
  if (sys::fs::getUniqueID(Name, Id))
    return std::nullopt;
  return FileIdentity(Id.getDevice(), Id.getFile());
#endif
}

std::string rc::windowsCommandLine() {
  std::string Line;
#ifdef _WIN32
  SmallString<256> Utf8;
  const wchar_t *Wide = GetCommandLineW();
  if (!sys::windows::UTF16ToUTF8(Wide, wcslen(Wide), Utf8))
    Line = std::string(Utf8);
#endif
  return Line;
}

bool rc::isHiddenFile(StringRef Name) {
#ifdef _WIN32
  SmallVector<wchar_t, 128> Wide;
  if (sys::windows::widenPath(Name, Wide))
    return false;
  DWORD Attributes = ::GetFileAttributesW(Wide.data());
  return Attributes != INVALID_FILE_ATTRIBUTES &&
         (Attributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM));
#else
  return false;
#endif
}

std::string rc::utf16BytesToUtf8(StringRef Bytes) {
  Bytes.consume_front("\xff\xfe");
  SmallVector<UTF16, 0> Units;
  for (size_t I = 0; I + 1 < Bytes.size(); I += 2)
    Units.push_back(uint8_t(Bytes[I]) | uint8_t(Bytes[I + 1]) << 8);
  std::string Out;
  utf16ToUtf8(Units, Out);
  return Out;
}

bool rc::encodeBestFit(int CodePage, uint32_t C, SmallVectorImpl<char> &Out) {
  if (C < 0x80) {
    Out.push_back(C);
    return true;
  }
  if (CodePage == 65001) {
    // An unpaired surrogate has no bytes.
    if (C >= 0xD800 && C <= 0xDFFF)
      C = 0xFFFD;
    char Buf[UNI_MAX_UTF8_BYTES_PER_CODE_POINT];
    char *P = Buf;
    if (!ConvertCodePointToUTF8(C, P))
      return false;
    Out.append(Buf, P);
    return true;
  }
  if (CodePage == 1252) {
    if (C >= 0xA0 && C <= 0xFF) {
      Out.push_back(C);
      return true;
    }
    for (unsigned I = 0; I != 32; ++I)
      if (CP1252High[I] == C) {
        Out.push_back(0x80 + I);
        return true;
      }
    auto *It =
        std::lower_bound(std::begin(BestFit1252), std::end(BestFit1252), C,
                         [](const auto &E, uint32_t V) { return E.CP < V; });
    Out.push_back(It != std::end(BestFit1252) && It->CP == C ? It->Byte : '?');
    return true;
  }
#ifdef _WIN32
  wchar_t W[2];
  int WN = 1;
  if (C >= 0x10000) {
    W[0] = 0xD800 + ((C - 0x10000) >> 10);
    W[1] = 0xDC00 + ((C - 0x10000) & 0x3FF);
    WN = 2;
  } else {
    W[0] = C;
  }
  char Buf[8];
  int N = ::WideCharToMultiByte(CodePage, 0, W, WN, Buf, sizeof(Buf), nullptr,
                                nullptr);
  if (N <= 0)
    return false;
  Out.append(Buf, Buf + N);
  return true;
#else
  auto Conv =
      TextEncodingConverter::create("UTF-8", ("." + Twine(CodePage)).str());
  if (!Conv)
    return false;
  char Buf[UNI_MAX_UTF8_BYTES_PER_CODE_POINT];
  char *P = Buf;
  if (!ConvertCodePointToUTF8(C, P))
    return false;
  SmallString<8> Res;
  std::error_code EC = Conv->convert(StringRef(Buf, P - Buf), Res);
  if (EC && EC != std::errc::result_out_of_range)
    return false;
  Out.append(Res.begin(), Res.end());
  return true;
#endif
}
