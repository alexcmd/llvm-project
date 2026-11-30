//===-- ResourceFileWriter.cpp --------------------------------*- C++-*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===---------------------------------------------------------------------===//
//
// This implements the visitor serializing resources to a .res stream.
//
//===---------------------------------------------------------------------===//

#include "ResourceFileWriter.h"
#include "CodePageSupport.h"
#include "ResourceScriptRcParser.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/Object/WindowsResource.h"
#include "llvm/Support/ConvertUTF.h"
#include "llvm/Support/Endian.h"
#include "llvm/Support/EndianStream.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/Process.h"
#include "llvm/Support/TextEncoding.h"
#include <optional>

using namespace llvm::support;

// Take an expression returning llvm::Error and forward the error if it exists.
#define RETURN_IF_ERROR(Expr)                                                  \
  if (auto Err = (Expr))                                                       \
    return Err;

namespace llvm {
namespace rc {

// Class that employs RAII to save the current FileWriter object state
// and revert to it as soon as we leave the scope. This is useful if resources
// declare their own resource-local statements.
class ContextKeeper {
  ResourceFileWriter *FileWriter;
  ResourceFileWriter::ObjectInfo SavedInfo;

public:
  ContextKeeper(ResourceFileWriter *V)
      : FileWriter(V), SavedInfo(V->ObjectData) {}
  ~ContextKeeper() { FileWriter->ObjectData = SavedInfo; }
};

static Error createError(const Twine &Message,
                         std::errc Type = std::errc::invalid_argument) {
  return make_error<StringError>(Message, std::make_error_code(Type));
}

// openrt RC-MESSAGES: rc.exe takes any number and writes its low bits; the
// windres mode has an error for one that does not fit.
#define RETURN_IF_RANGE_ERROR(Expr)                                            \
  do {                                                                         \
    if (!Params.RcMode)                                                        \
      RETURN_IF_ERROR(Expr);                                                   \
  } while (false)

static Error checkNumberFits(uint32_t Number, size_t MaxBits,
                             const Twine &FieldName) {
  assert(1 <= MaxBits && MaxBits <= 32);
  if (!(Number >> MaxBits))
    return Error::success();
  return createError(FieldName + " (" + Twine(Number) + ") does not fit in " +
                         Twine(MaxBits) + " bits.",
                     std::errc::value_too_large);
}

template <typename FitType>
static Error checkNumberFits(uint32_t Number, const Twine &FieldName) {
  return checkNumberFits(Number, sizeof(FitType) * 8, FieldName);
}

// A similar function for signed integers.
template <typename FitType>
static Error checkSignedNumberFits(uint32_t Number, const Twine &FieldName,
                                   bool CanBeNegative) {
  int32_t SignedNum = Number;
  if (SignedNum < std::numeric_limits<FitType>::min() ||
      SignedNum > std::numeric_limits<FitType>::max())
    return createError(FieldName + " (" + Twine(SignedNum) +
                           ") does not fit in " + Twine(sizeof(FitType) * 8) +
                           "-bit signed integer type.",
                       std::errc::value_too_large);

  if (!CanBeNegative && SignedNum < 0)
    return createError(FieldName + " (" + Twine(SignedNum) +
                       ") cannot be negative.");

  return Error::success();
}

static Error checkRCInt(RCInt Number, const Twine &FieldName) {
  if (Number.isLong())
    return Error::success();
  return checkNumberFits<uint16_t>(Number, FieldName);
}

static Error checkIntOrString(IntOrString Value, const Twine &FieldName) {
  if (!Value.isInt())
    return Error::success();
  return checkNumberFits<uint16_t>(Value.getInt(), FieldName);
}

static bool stripQuotes(StringRef &Str, bool &IsLongString) {
  if (!Str.contains('"'))
    return false;

  // Just take the contents of the string, checking if it's been marked long.
  IsLongString = Str.starts_with_insensitive("L");
  if (IsLongString)
    Str = Str.drop_front();

  bool StripSuccess = Str.consume_front("\"") && Str.consume_back("\"");
  (void)StripSuccess;
  assert(StripSuccess && "Strings should be enclosed in quotes.");
  return true;
}

static UTF16 cp1252ToUnicode(unsigned char C) {
  static const UTF16 Map80[] = {
      0x20ac, 0x0081, 0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021,
      0x02c6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008d, 0x017d, 0x008f,
      0x0090, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014,
      0x02dc, 0x2122, 0x0161, 0x203a, 0x0153, 0x009d, 0x017e, 0x0178,
  };
  if (C >= 0x80 && C <= 0x9F)
    return Map80[C - 0x80];
  return C;
}

// Describes a way to handle '\0' characters when processing the string.
// rc.exe tool sometimes behaves in a weird way in postprocessing.
// If the string to be output is equivalent to a C-string (e.g. in MENU
// titles), string is (predictably) truncated after first 0-byte.
// When outputting a string table, the behavior is equivalent to appending
// '\0\0' at the end of the string, and then stripping the string
// before the first '\0\0' occurrence.
// Finally, when handling strings in user-defined resources, 0-bytes
// aren't stripped, nor do they terminate the string.

enum class NullHandlingMethod {
  UserResource,   // Don't terminate string on '\0'.
  CutAtNull,      // Terminate string on '\0'.
  CutAtDoubleNull // Terminate string on '\0\0'; strip final '\0'.
};

// Parses an identifier or string and returns a processed version of it:
//   * Strip the string boundary quotes.
//   * Convert the input code page characters to UTF16.
//   * Squash "" to a single ".
//   * Replace the escape sequences with their processed version.
// For identifiers, this is no-op.
// openrt RC-STRING-CHARS: UTF-8 read as Windows reads it
// (MultiByteToWideChar(65001)): an invalid byte, or the longest invalid start
// of a sequence, is U+FFFD (observed, rc.exe /c65001: RCDATA "\xC6\x41" is
// EF BF BD 41).
static void decodeUTF8Lenient(ArrayRef<uint8_t> In,
                              SmallVectorImpl<UTF32> &Out) {
  size_t I = 0, N = In.size();
  while (I < N) {
    uint8_t B = In[I];
    if (B < 0x80) {
      Out.push_back(B);
      ++I;
      continue;
    }
    unsigned Len;
    UTF32 C;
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
      Out.push_back(C);
      I += Len;
    } else {
      Out.push_back(0xFFFD);
      I += J;
    }
  }
}

// openrt RC-STRING-CHARS: bytes in a code page to code points (Windows'
// reading: an invalid double-byte pair is one substitute character).
static Error decodeCodePage(int CodePage, ArrayRef<uint8_t> In,
                            SmallVectorImpl<UTF32> &Out) {
  if (llvm::all_of(In, [](uint8_t B) { return B < 0x80; })) {
    Out.append(In.begin(), In.end());
    return Error::success();
  }
  if (CodePage == CpUtf8) {
    decodeUTF8Lenient(In, Out);
    return Error::success();
  }
  if (CodePage == CpWin1252) {
    for (uint8_t B : In)
      Out.push_back(cp1252ToUnicode(B));
    return Error::success();
  }
  SmallString<64> Text;
  auto Conv = TextEncodingConverter::create(("." + Twine(CodePage)).str(),
                                            "UTF-8");
  if (!Conv || Conv->convert(toStringRef(In), Text))
    return createError("Non-ASCII 8-bit codepoint can't be interpreted in "
                       "the current codepage");
  decodeUTF8Lenient(arrayRefFromStringRef(Text), Out);
  return Error::success();
}

// openrt RC-STRING-LINES: the text of a string literal as rc.exe takes it: a
// line break in it is a space and a newline, the white space and empty lines
// after it are dropped, a lone carriage return is dropped and a tab goes to
// the next multiple of 8 columns (observed: "a\r\n   b" is "a \nb",
// "a\r\rb" is "ab"). The parts between line breaks are returned.
static void splitStringLines(StringRef Body, unsigned Column, int CodePage,
                             bool Markers,
                             SmallVectorImpl<std::string> &Parts) {
  Parts.emplace_back();
  unsigned Col = Column;
  auto IsBreak = [Markers](char C) {
    return C == '\n' || (Markers && C == '\x01');
  };
  for (size_t I = 0; I < Body.size(); ++I) {
    char C = Body[I];
    if (C == '\r')
      continue;
    if (IsBreak(C)) {
      size_t J = I + 1;
      while (J < Body.size() && (Body[J] == ' ' || Body[J] == '\t' ||
                                 Body[J] == '\r' || IsBreak(Body[J])))
        ++J;
      I = J - 1;
      Parts.emplace_back();
      Col = 0;
      continue;
    }
    if (C == '\t') {
      unsigned N = 8 - Col % 8;
      Parts.back().append(N, ' ');
      Col += N;
      continue;
    }
    Parts.back().push_back(C);
    if (!(CodePage == CpUtf8 && ((unsigned char)C & 0xC0) == 0x80))
      ++Col;
  }
}

// openrt RC-STRING-CHARS: units of a narrow user-resource string before it is
// written: a byte from the script (high ones tagged, they are read in the
// script's code page), a byte from an escape (written as it is), a line break.
static constexpr UTF16 RawTag = 0xF000, LineBreakUnit = 0xF100;
static bool isRawUnit(UTF16 U) { return (U & 0xFF00) == RawTag; }

// openrt RC-STRING-CHARS: writes the units of a narrow user-resource string,
// read in \p CodePage, in \p NarrowCodePage, as rc.exe (observed):
//  - the same page: the bytes as Windows reads and writes them back (a
//    double-byte pair that is not a character becomes the substitute, 932
//    "\x82 " is 81 45; invalid UTF-8 is EF BF BD; a single-byte page keeps
//    every byte), escapes included ("\x82\xA0" under /c932 is 82 A0);
//  - another page: script characters with best fit ("\xA5\xB3" in 1250 is
//    41 6C in 1252), a lead byte with the unit after it (also an escape) as
//    one character, escaped bytes as they are ("\351\x80" is E9 80); in UTF-8
//    escapes are part of the sequences ("\xC6" is '?').
static Error writeNarrowUnits(ArrayRef<UTF16> Units, int CodePage,
                              int NarrowCodePage,
                              SmallVectorImpl<UTF16> &Result) {
  SmallVector<char, 8> Enc;
  auto Emit = [&](ArrayRef<UTF32> Chars) -> Error {
    for (UTF32 C : Chars) {
      Enc.clear();
      if (!rc::encodeBestFit(NarrowCodePage, C, Enc))
        return createError("Unable to write a character in code page " +
                           Twine(NarrowCodePage));
      for (char B : Enc)
        Result.push_back((unsigned char)B);
    }
    return Error::success();
  };
  auto Bytes = [](ArrayRef<UTF16> Run) {
    SmallVector<uint8_t, 64> B;
    for (UTF16 U : Run)
      B.push_back(U & 0xFF);
    return B;
  };
  bool DoubleByte = rc::isDoubleByteCodePage(CodePage);
  size_t I = 0;
  while (true) {
    size_t J = I;
    while (J < Units.size() && Units[J] != LineBreakUnit)
      ++J;
    ArrayRef<UTF16> Run = Units.slice(I, J - I);
    SmallVector<UTF32, 64> Chars;
    if (CodePage == NarrowCodePage) {
      SmallVector<uint8_t, 64> B = Bytes(Run);
      if (CodePage == CpUtf8 || DoubleByte) {
        RETURN_IF_ERROR(decodeCodePage(CodePage, B, Chars));
        RETURN_IF_ERROR(Emit(Chars));
      } else {
        Result.append(B.begin(), B.end());
      }
    } else if (CodePage == CpUtf8) {
      RETURN_IF_ERROR(decodeCodePage(CodePage, Bytes(Run), Chars));
      RETURN_IF_ERROR(Emit(Chars));
    } else {
      for (size_t K = 0; K < Run.size(); ++K) {
        UTF16 U = Run[K];
        if (!isRawUnit(U)) {
          Result.push_back(U);
          continue;
        }
        uint8_t Pair[2] = {uint8_t(U & 0xFF), 0};
        size_t Len = 1;
        if (DoubleByte && rc::isCodePageLeadByte(CodePage, Pair[0]) &&
            K + 1 < Run.size()) {
          Pair[1] = Run[++K] & 0xFF;
          Len = 2;
        }
        Chars.clear();
        RETURN_IF_ERROR(
            decodeCodePage(CodePage, ArrayRef<uint8_t>(Pair, Len), Chars));
        RETURN_IF_ERROR(Emit(Chars));
      }
    }
    if (J == Units.size())
      break;
    Result.push_back(' ');
    Result.push_back('\n');
    I = J + 1;
  }
  return Error::success();
}

// openrt RC-STRING-CHARS: the last unit is a lead byte without its second
// byte yet.
static bool endsWithLeadUnit(ArrayRef<UTF16> Units, int CodePage) {
  bool Lead = false;
  for (UTF16 U : Units)
    Lead = !Lead && U != LineBreakUnit &&
           rc::isCodePageLeadByte(CodePage, U & 0xFF) &&
           (isRawUnit(U) || U <= 0xFF);
  return Lead;
}

static Error processString(StringRef Str, NullHandlingMethod NullHandler,
                           bool &IsLongString, SmallVectorImpl<UTF16> &Result,
                           int CodePage, int NarrowCodePage = -1,
                           unsigned Column = 0, bool Markers = false,
                           int EscapeCodePage = -1) {
  bool IsString = stripQuotes(Str, IsLongString);
  if (NarrowCodePage < 0)
    NarrowCodePage = CodePage;
  // openrt RC-UTF16-SOURCE: a narrow user-resource string of a UTF-16 script
  // is the text in the code page it is written in.
  std::string NarrowText;
  if (EscapeCodePage >= 0 && IsString && !IsLongString &&
      NullHandler == NullHandlingMethod::UserResource) {
    SmallVector<UTF32, 64> Text;
    SmallVector<char, 8> Enc;
    decodeUTF8Lenient(arrayRefFromStringRef(Str), Text);
    for (UTF32 C : Text) {
      Enc.clear();
      if (!rc::encodeBestFit(NarrowCodePage, C, Enc))
        return createError("Unable to write a character in code page " +
                           Twine(NarrowCodePage));
      NarrowText.append(Enc.begin(), Enc.end());
    }
    Str = NarrowText;
    CodePage = NarrowCodePage;
  }
  // openrt RC-STRING-CHARS: a narrow user-resource string is bytes: read in
  // the script's code page, written in NarrowCodePage (writeNarrowUnits).
  bool NarrowUnits = IsString && !IsLongString &&
                     NullHandler == NullHandlingMethod::UserResource &&
                     CodePage != CpAcp && NarrowCodePage != CpAcp;
  SmallVector<UTF16, 128> Chars;
  // openrt RC-STRING-LINES: the parts of the string between line breaks.
  SmallVector<std::string, 1> Parts;
  if (IsString)
    splitStringLines(Str, Column + (IsLongString ? 2 : 1), CodePage, Markers,
                     Parts);
  else
    Parts.push_back(Str.str());
  // openrt RC-PRAGMA-CODEPAGE: one conversion for this string's code page,
  // made only for a string with a non-ASCII byte or an escape.
  bool OtherCodePage =
      CodePage != CpUtf8 && CodePage != CpWin1252 && CodePage != CpAcp;
  std::optional<TextEncodingConverter> CPConv;
  if (OtherCodePage && IsString &&
      llvm::any_of(Str, [](char C) {
        return (unsigned char)C >= 0x80 || C == '\\';
      }))
    if (auto C = TextEncodingConverter::create(("." + Twine(CodePage)).str(),
                                               "UTF-8"))
      CPConv.emplace(std::move(*C));

  for (size_t PartNo = 0; PartNo != Parts.size(); ++PartNo) {
    StringRef Part = Parts[PartNo];
    if (PartNo) {
      if (NarrowUnits) {
        Chars.push_back(LineBreakUnit);
      } else {
        Chars.push_back(' ');
        Chars.push_back('\n');
      }
    }
    if (NarrowUnits) {
      for (char C : Part)
        Chars.push_back((unsigned char)C < 0x80 ? (unsigned char)C
                                                : RawTag | (unsigned char)C);
      continue;
    }
    // Convert the input bytes according to the chosen codepage.
    if (CodePage == CpUtf8) {
      // openrt RC-STRING-CHARS: invalid UTF-8 is U+FFFD (observed, rc.exe
      // /c65001: STRINGTABLE "\xC6\xE8" as bytes is U+FFFD U+FFFD).
      SmallVector<UTF32, 128> P;
      decodeUTF8Lenient(arrayRefFromStringRef(Part), P);
      for (UTF32 C : P) {
        if (C >= 0x10000) {
          Chars.push_back(0xD800 + ((C - 0x10000) >> 10));
          Chars.push_back(0xDC00 + ((C - 0x10000) & 0x3FF));
        } else {
          Chars.push_back(C);
        }
      }
    } else if (CodePage == CpWin1252) {
      for (char C : Part)
        Chars.push_back(cp1252ToUnicode((unsigned char)C));
    } else {
      // openrt RC-PRAGMA-CODEPAGE: other code pages (#pragma code_page(1251),
      // (932), ... as Visual Studio writes them) through llvm's Windows code
      // page conversion (single-byte pages built in), as rc.exe reads them.
      // Plain ASCII needs none; without a conversion a non-ASCII byte is an
      // error.
      bool ASCII =
          llvm::all_of(Part, [](char C) { return (unsigned char)C < 0x80; });
      if (ASCII) {
        for (char C : Part)
          Chars.push_back((unsigned char)C);
      } else {
        SmallString<128> UTF8;
        if (!CPConv || CPConv->convert(Part, UTF8)) {
          for (char C : Part)
            if ((unsigned char)C > 0x7F)
              return createError("Non-ASCII 8-bit codepoint (" + Twine(C) +
                                 ") can't be interpreted in the current "
                                 "codepage");
        }
        SmallVector<UTF16, 128> P;
        convertUTF8ToUTF16String(UTF8, P);
        Chars.append(P.begin(), P.end());
      }
    }
  }

  if (!IsString) {
    // It's an identifier if it's not a string. Make all characters uppercase.
    for (UTF16 &Ch : Chars) {
      assert(Ch <= 0x7F && "We didn't allow identifiers to be non-ASCII");
      Ch = toupper(Ch);
    }
    Result.swap(Chars);
    return Error::success();
  }
  Result.reserve(Chars.size());
  size_t Pos = 0;

  auto AddRes = [&Result, NullHandler, IsLongString,
                 NarrowUnits](UTF16 Char) -> Error {
    if (!IsLongString && !NarrowUnits) {
      if (NullHandler == NullHandlingMethod::UserResource) {
        // Narrow strings in user-defined resources are *not* output in
        // UTF-16 format.
        if (Char > 0xFF)
          return createError("Non-8-bit codepoint (" + Twine(Char) +
                             ") can't occur in a user-defined narrow string");
      }
    }

    Result.push_back(Char);
    return Error::success();
  };
  // openrt RC-STRING-CHARS: where an escape whose value is a lead byte ended
  // (a quote right after it belongs to the string, see tokenizeRC).
  size_t EscapedLeadEnd = ~size_t(0);
  auto AddEscapedChar = [&AddRes, IsLongString, CodePage, NarrowUnits, &CPConv,
                         &EscapedLeadEnd, &Result,
                         EscapeCodePage](UTF16 Char) -> Error {
    if (Char <= 0xFF && rc::isCodePageLeadByte(CodePage, Char))
      EscapedLeadEnd = Result.size() + 1;
    if (NarrowUnits) {
      // openrt RC-STRING-CHARS: the byte as it is (writeNarrowUnits).
      if (Char > 0xFF)
        return createError("Non-8-bit escaped char (" + Twine(Char) +
                           ") can't occur in narrow string");
      // openrt RC-UTF16-SOURCE: in UTF-8 an escaped byte is U+FFFD on its own.
      if (EscapeCodePage == CpUtf8 && Char >= 0x80) {
        for (UTF16 B : {0xEF, 0xBF, 0xBD})
          RETURN_IF_ERROR(AddRes(RawTag | B));
        return Error::success();
      }
      return AddRes(Char);
    }
    if (!IsLongString) {
      // Escaped chars in narrow strings have to be interpreted according to
      // the chosen code page.
      if (Char > 0xFF)
        return createError("Non-8-bit escaped char (" + Twine(Char) +
                           ") can't occur in narrow string");
      if (EscapeCodePage >= 0 && EscapeCodePage != CpUtf8) {
        // openrt RC-UTF16-SOURCE: a byte of the code page.
        SmallVector<UTF32, 2> C;
        uint8_t Byte = uint8_t(Char);
        RETURN_IF_ERROR(decodeCodePage(EscapeCodePage, Byte, C));
        Char = C.empty() ? 0 : UTF16(C[0]);
      } else if (CodePage == CpUtf8) {
        // openrt RC-STRING-CHARS: a byte that is not a character is U+FFFD
        // (observed, rc.exe /c65001: STRINGTABLE "\xc3\xa5" is U+FFFD
        // U+FFFD).
        if (Char >= 0x80)
          Char = 0xFFFD;
      } else if (CodePage == CpWin1252) {
        Char = cp1252ToUnicode(Char);
      } else if (CPConv) {
        // openrt RC-PRAGMA-CODEPAGE: in a UTF-16 string an escaped byte is
        // taken as in 1252 (observed, rc.exe: "\xC6" under code_page(1251)
        // is U+00C6 in a STRINGTABLE).
        Char = cp1252ToUnicode(Char);
      } else {
        // Unknown/unsupported codepage, only allow ASCII input.
        if (Char > 0x7F)
          return createError("Non-ASCII 8-bit codepoint (" + Twine(Char) +
                             ") can't "
                             "occur in a non-Unicode string");
      }
    }

    return AddRes(Char);
  };

  while (Pos < Chars.size()) {
    UTF16 CurChar = Chars[Pos];
    ++Pos;

    // Strip double "".
    if (CurChar == '"') {
      if (Pos == Chars.size() || Chars[Pos] != '"') {
        // openrt RC-STRING-CHARS: a quote after a lead byte is its second
        // byte (tokenizeRC); after an escape in a UTF-16 string it is dropped.
        if (NarrowUnits && endsWithLeadUnit(Result, CodePage)) {
          RETURN_IF_ERROR(AddRes(RawTag | '"'));
          continue;
        }
        if (EscapedLeadEnd == Result.size())
          continue;
        return createError("Expected \"\"");
      }
      ++Pos;
      RETURN_IF_ERROR(AddRes('"'));
      continue;
    }

    if (CurChar == '\\') {
      // openrt RC-STRING-CHARS: a backslash that ends the string is itself
      // (it is the second byte of a double-byte character; observed, rc.exe
      // under code_page(932): "\x82\x5C" as bytes is one character).
      if (Pos == Chars.size()) {
        RETURN_IF_ERROR(AddRes(NarrowUnits ? RawTag | '\\' : '\\'));
        continue;
      }
      UTF16 TypeChar = Chars[Pos];
      ++Pos;

      if (TypeChar == 'x' || TypeChar == 'X') {
        // Read a hex number. Max number of characters to read differs between
        // narrow and wide strings.
        UTF16 ReadInt = 0;
        size_t RemainingChars = IsLongString ? 4 : 2;
        // We don't want to read non-ASCII hex digits. std:: functions past
        // 0xFF invoke UB.
        //
        // FIXME: actually, Microsoft version probably doesn't check this
        // condition and uses their Unicode version of 'isxdigit'. However,
        // there are some hex-digit Unicode character outside of ASCII, and
        // some of these are actually accepted by rc.exe, the notable example
        // being fullwidth forms (U+FF10..U+FF19 etc.) These can be written
        // instead of ASCII digits in \x... escape sequence and get accepted.
        // However, the resulting hexcodes seem totally unpredictable.
        // We think it's infeasible to try to reproduce this behavior, nor to
        // put effort in order to detect it.
        while (RemainingChars && Pos < Chars.size() && Chars[Pos] < 0x80) {
          if (!isxdigit(Chars[Pos]))
            break;
          char Digit = tolower(Chars[Pos]);
          ++Pos;

          ReadInt <<= 4;
          if (isdigit(Digit))
            ReadInt |= Digit - '0';
          else
            ReadInt |= Digit - 'a' + 10;

          --RemainingChars;
        }

        RETURN_IF_ERROR(AddEscapedChar(ReadInt));
        continue;
      }

      if (TypeChar >= '0' && TypeChar < '8') {
        // Read an octal number. Note that we've already read the first digit.
        UTF16 ReadInt = TypeChar - '0';
        size_t RemainingChars = IsLongString ? 6 : 2;

        while (RemainingChars && Pos < Chars.size() && Chars[Pos] >= '0' &&
               Chars[Pos] < '8') {
          ReadInt <<= 3;
          ReadInt |= Chars[Pos] - '0';
          --RemainingChars;
          ++Pos;
        }

        RETURN_IF_ERROR(AddEscapedChar(ReadInt));

        continue;
      }

      switch (TypeChar) {
      case 'A':
      case 'a':
        // Windows '\a' translates into '\b' (Backspace).
        RETURN_IF_ERROR(AddRes('\b'));
        break;

      case 'n': // Somehow, RC doesn't recognize '\N' and '\R'.
        RETURN_IF_ERROR(AddRes('\n'));
        break;

      case 'r':
        RETURN_IF_ERROR(AddRes('\r'));
        break;

      case 'T':
      case 't':
        RETURN_IF_ERROR(AddRes('\t'));
        break;

      case '\\':
        RETURN_IF_ERROR(AddRes('\\'));
        break;

      case '"':
        // RC accepts \" only if another " comes afterwards; then, \"" means
        // a single ".
        if (Pos == Chars.size() || Chars[Pos] != '"')
          return createError("Expected \\\"\"");
        ++Pos;
        RETURN_IF_ERROR(AddRes('"'));
        break;

      default:
        // If TypeChar means nothing, \ is should be output to stdout with
        // following char. However, rc.exe consumes these characters when
        // dealing with wide strings.
        if (!IsLongString) {
          RETURN_IF_ERROR(AddRes('\\'));
          RETURN_IF_ERROR(AddRes(TypeChar));
        }
        break;
      }

      continue;
    }

    // If nothing interesting happens, just output the character.
    RETURN_IF_ERROR(AddRes(CurChar));
  }

  if (NarrowUnits) {
    SmallVector<UTF16, 128> Units;
    Units.swap(Result);
    RETURN_IF_ERROR(
        writeNarrowUnits(Units, CodePage, NarrowCodePage, Result));
  }

  switch (NullHandler) {
  case NullHandlingMethod::CutAtNull:
    for (size_t Pos = 0; Pos < Result.size(); ++Pos)
      if (Result[Pos] == '\0')
        Result.resize(Pos);
    break;

  case NullHandlingMethod::CutAtDoubleNull:
    for (size_t Pos = 0; Pos + 1 < Result.size(); ++Pos)
      if (Result[Pos] == '\0' && Result[Pos + 1] == '\0')
        Result.resize(Pos);
    if (Result.size() > 0 && Result.back() == '\0')
      Result.pop_back();
    break;

  case NullHandlingMethod::UserResource:
    break;
  }

  return Error::success();
}

uint64_t ResourceFileWriter::writeObject(const ArrayRef<uint8_t> Data) {
  uint64_t Result = tell();
  FS->write((const char *)Data.begin(), Data.size());
  return Result;
}

Error ResourceFileWriter::writeCString(StringRef Str, bool WriteTerminator) {
  SmallVector<UTF16, 128> ProcessedString;
  bool IsLongString;
  RETURN_IF_ERROR(processString(
      Str, NullHandlingMethod::CutAtNull, IsLongString, ProcessedString,
      Params.codePageAt(Str), -1, Params.columnAt(Str), Params.LineBreakMarkers,
      Params.escapeCodePageAt(Str)));
  for (auto Ch : ProcessedString)
    writeInt<uint16_t>(Ch);
  if (WriteTerminator)
    writeInt<uint16_t>(0);
  return Error::success();
}

std::vector<UTF16> ResourceFileWriter::decodeString(StringRef Str) const {
  SmallVector<UTF16, 128> Chars;
  bool IsLongString;
  if (Error E = processString(Str, NullHandlingMethod::CutAtNull, IsLongString,
                              Chars, Params.codePageAt(Str), -1,
                              Params.columnAt(Str), Params.LineBreakMarkers,
                              Params.escapeCodePageAt(Str))) {
    consumeError(std::move(E));
    Chars.clear();
  }
  return std::vector<UTF16>(Chars.begin(), Chars.end());
}

// openrt RC-MESSAGES: a name as it is in the script, with any quotes.
Error ResourceFileWriter::writeRawName(StringRef Name, bool Upper) {
  std::string Literal = "\"";
  for (char C : Name) {
    if (C == '"' || C == '\\')
      Literal.push_back(C);
    Literal.push_back(Upper ? toUpper(C) : C);
  }
  Literal.push_back('"');
  SmallVector<UTF16, 128> Chars;
  bool IsLongString;
  RETURN_IF_ERROR(processString(Literal, NullHandlingMethod::CutAtNull,
                                IsLongString, Chars, Params.codePageAt(Name)));
  for (auto Ch : Chars)
    writeInt<uint16_t>(Ch);
  writeInt<uint16_t>(0);
  return Error::success();
}

Error ResourceFileWriter::writeIdentifier(const IntOrString &Ident) {
  if (Params.RcMode && !Ident.isInt())
    return writeRawName(Ident.getString(), /*Upper=*/true);
  return writeIntOrString(Ident);
}

Error ResourceFileWriter::writeIntOrString(const IntOrString &Value) {
  if (!Value.isInt())
    return writeCString(Value.getString());

  writeInt<uint16_t>(0xFFFF);
  writeInt<uint16_t>(Value.getInt());
  return Error::success();
}

void ResourceFileWriter::writeRCInt(RCInt Value) {
  if (Value.isLong())
    writeInt<uint32_t>(Value);
  else
    writeInt<uint16_t>(Value);
}

Error ResourceFileWriter::appendFile(StringRef Filename) {
  bool IsLong;
  stripQuotes(Filename, IsLong);

  auto File = loadFile(Filename);
  if (!File)
    return File.takeError();

  *FS << (*File)->getBuffer();
  return Error::success();
}

void ResourceFileWriter::padStream(uint64_t Length) {
  assert(Length > 0);
  uint64_t Location = tell();
  Location %= Length;
  uint64_t Pad = (Length - Location) % Length;
  for (uint64_t i = 0; i < Pad; ++i)
    writeInt<uint8_t>(0);
}

Error ResourceFileWriter::handleError(Error Err, const RCResource *Res) {
  if (Err && Params.RcMode)
    return Err;
  if (Err)
    return joinErrors(createError("Error in " + Res->getResourceTypeName() +
                                  " statement (ID " + Twine(Res->ResName) +
                                  "): "),
                      std::move(Err));
  return Error::success();
}

Error ResourceFileWriter::visitNullResource(const RCResource *Res) {
  return writeResource(Res, &ResourceFileWriter::writeNullBody);
}

Error ResourceFileWriter::visitAcceleratorsResource(const RCResource *Res) {
  return writeResource(Res, &ResourceFileWriter::writeAcceleratorsBody);
}

Error ResourceFileWriter::visitBitmapResource(const RCResource *Res) {
  return writeResource(Res, &ResourceFileWriter::writeBitmapBody);
}

Error ResourceFileWriter::visitCursorResource(const RCResource *Res) {
  return handleError(visitIconOrCursorResource(Res), Res);
}

Error ResourceFileWriter::visitDialogResource(const RCResource *Res) {
  return writeResource(Res, &ResourceFileWriter::writeDialogBody);
}

Error ResourceFileWriter::visitIconResource(const RCResource *Res) {
  return handleError(visitIconOrCursorResource(Res), Res);
}

Error ResourceFileWriter::visitCaptionStmt(const CaptionStmt *Stmt) {
  ObjectData.Caption = Stmt->Value;
  return Error::success();
}

Error ResourceFileWriter::visitClassStmt(const ClassStmt *Stmt) {
  ObjectData.Class = Stmt->Value;
  return Error::success();
}

Error ResourceFileWriter::visitHTMLResource(const RCResource *Res) {
  return writeResource(Res, &ResourceFileWriter::writeHTMLBody);
}

Error ResourceFileWriter::visitMenuResource(const RCResource *Res) {
  return writeResource(Res, &ResourceFileWriter::writeMenuBody);
}

Error ResourceFileWriter::visitMenuExResource(const RCResource *Res) {
  return writeResource(Res, &ResourceFileWriter::writeMenuExBody);
}

Error ResourceFileWriter::visitStringTableResource(const RCResource *Base) {
  const auto *Res = cast<StringTableResource>(Base);

  ContextKeeper RAII(this);
  RETURN_IF_ERROR(Res->applyStmts(this));

  for (auto &String : Res->Table) {
    RETURN_IF_RANGE_ERROR(checkNumberFits<uint16_t>(String.first, "String ID"));
    uint16_t BundleID = String.first >> 4;
    StringTableInfo::BundleKey Key(BundleID, ObjectData.LanguageInfo);
    auto &BundleData = StringTableData.BundleData;
    auto Iter = BundleData.find(Key);

    if (Iter == BundleData.end()) {
      // Need to create a bundle.
      StringTableData.BundleList.push_back(Key);
      auto EmplaceResult = BundleData.emplace(
          Key, StringTableInfo::Bundle(ObjectData, Res->MemoryFlags));
      assert(EmplaceResult.second && "Could not create a bundle");
      Iter = EmplaceResult.first;
    }

    RETURN_IF_ERROR(
        insertStringIntoBundle(Iter->second, String.first, String.second));
  }

  return Error::success();
}

Error ResourceFileWriter::visitUserDefinedResource(const RCResource *Res) {
  return writeResource(Res, &ResourceFileWriter::writeUserDefinedBody);
}

Error ResourceFileWriter::visitVersionInfoResource(const RCResource *Res) {
  return writeResource(Res, &ResourceFileWriter::writeVersionInfoBody);
}

Error ResourceFileWriter::visitCharacteristicsStmt(
    const CharacteristicsStmt *Stmt) {
  ObjectData.Characteristics = Stmt->Value;
  return Error::success();
}

Error ResourceFileWriter::visitExStyleStmt(const ExStyleStmt *Stmt) {
  ObjectData.ExStyle = Stmt->Value;
  return Error::success();
}

Error ResourceFileWriter::visitFontStmt(const FontStmt *Stmt) {
  RETURN_IF_RANGE_ERROR(checkNumberFits<uint16_t>(Stmt->Size, "Font size"));
  RETURN_IF_RANGE_ERROR(checkNumberFits<uint16_t>(Stmt->Weight, "Font weight"));
  RETURN_IF_RANGE_ERROR(
      checkNumberFits<uint8_t>(Stmt->Charset, "Font charset"));
  ObjectInfo::FontInfo Font{Stmt->Size, Stmt->Name, Stmt->Weight, Stmt->Italic,
                            Stmt->Charset};
  ObjectData.Font.emplace(Font);
  return Error::success();
}

Error ResourceFileWriter::visitLanguageStmt(const LanguageResource *Stmt) {
  RETURN_IF_RANGE_ERROR(checkNumberFits(Stmt->Lang, 10, "Primary language ID"));
  RETURN_IF_RANGE_ERROR(checkNumberFits(Stmt->SubLang, 6, "Sublanguage ID"));
  ObjectData.LanguageInfo = Stmt->Lang | (Stmt->SubLang << 10);
  return Error::success();
}

Error ResourceFileWriter::visitStyleStmt(const StyleStmt *Stmt) {
  ObjectData.Style = Stmt->Value;
  return Error::success();
}

Error ResourceFileWriter::visitVersionStmt(const VersionStmt *Stmt) {
  ObjectData.VersionInfo = Stmt->Value;
  return Error::success();
}

Error ResourceFileWriter::visitMenuStmt(const MenuStmt *Stmt) {
  ObjectData.Menu = Stmt->Value;
  return Error::success();
}

Error ResourceFileWriter::writeResource(
    const RCResource *Res,
    Error (ResourceFileWriter::*BodyWriter)(const RCResource *)) {
  // We don't know the sizes yet.
  object::WinResHeaderPrefix HeaderPrefix{ulittle32_t(0U), ulittle32_t(0U)};
  uint64_t HeaderLoc = writeObject(HeaderPrefix);

  auto ResType = Res->getResourceType();
  RETURN_IF_ERROR(checkIntOrString(ResType, "Resource type"));
  RETURN_IF_ERROR(checkIntOrString(Res->ResName, "Resource ID"));
  RETURN_IF_ERROR(handleError(writeIdentifier(ResType), Res));
  RETURN_IF_ERROR(handleError(writeIdentifier(Res->ResName), Res));

  // Apply the resource-local optional statements.
  ContextKeeper RAII(this);
  RETURN_IF_ERROR(handleError(Res->applyStmts(this), Res));

  padStream(sizeof(uint32_t));
  object::WinResHeaderSuffix HeaderSuffix{
      ulittle32_t(0), // DataVersion; seems to always be 0
      ulittle16_t(Res->MemoryFlags), ulittle16_t(ObjectData.LanguageInfo),
      ulittle32_t(ObjectData.VersionInfo),
      ulittle32_t(ObjectData.Characteristics)};
  writeObject(HeaderSuffix);

  uint64_t DataLoc = tell();
  RETURN_IF_ERROR(handleError((this->*BodyWriter)(Res), Res));
  // RETURN_IF_ERROR(handleError(dumpResource(Ctx)));

  // Update the sizes.
  HeaderPrefix.DataSize = tell() - DataLoc;
  HeaderPrefix.HeaderSize = DataLoc - HeaderLoc;
  writeObjectAt(HeaderPrefix, HeaderLoc);
  padStream(sizeof(uint32_t));

  return Error::success();
}

// --- NullResource helpers. --- //

Error ResourceFileWriter::writeNullBody(const RCResource *) {
  return Error::success();
}

// --- AcceleratorsResource helpers. --- //

Error ResourceFileWriter::writeSingleAccelerator(
    const AcceleratorsResource::Accelerator &Obj, bool IsLastItem) {
  using Accelerator = AcceleratorsResource::Accelerator;
  using Opt = Accelerator::Options;

  struct AccelTableEntry {
    ulittle16_t Flags;
    ulittle16_t ANSICode;
    ulittle16_t Id;
    uint16_t Padding;
  } Entry{ulittle16_t(0), ulittle16_t(0), ulittle16_t(0), 0};

  bool IsASCII = Obj.Flags & Opt::ASCII, IsVirtKey = Obj.Flags & Opt::VIRTKEY;

  // Remove ASCII flags (which doesn't occur in .res files).
  Entry.Flags = Obj.Flags & ~Opt::ASCII;

  if (IsLastItem)
    Entry.Flags |= 0x80;

  RETURN_IF_RANGE_ERROR(
      checkNumberFits<uint16_t>(Obj.Id, "ACCELERATORS entry ID"));
  Entry.Id = ulittle16_t(Obj.Id);

  auto createAccError = [&Obj](const char *Msg) {
    return createError("Accelerator ID " + Twine(Obj.Id) + ": " + Msg);
  };

  // openrt RC-MESSAGES: rc.exe takes these (VIRTKEY goes before ASCII); the
  // parser of the rc mode reports the errors and warnings.
  if (Params.RcMode) {
    Entry.ANSICode = ulittle16_t(
        Obj.Event.isInt()
            ? uint16_t(Obj.Event.getInt())
            : acceleratorKey(decodeString(Obj.Event.getString()), IsVirtKey));
    writeObject(Entry);
    return Error::success();
  }

  if (IsASCII && IsVirtKey)
    return createAccError("Accelerator can't be both ASCII and VIRTKEY");

  if (!IsVirtKey && (Obj.Flags & (Opt::SHIFT | Opt::CONTROL)))
    return createAccError("Can only apply SHIFT or CONTROL to VIRTKEY"
                          " accelerators");

  if (Obj.Event.isInt()) {
    if (!IsASCII && !IsVirtKey)
      return createAccError(
          "Accelerator with a numeric event must be either ASCII"
          " or VIRTKEY");

    uint32_t EventVal = Obj.Event.getInt();
    RETURN_IF_RANGE_ERROR(
        checkNumberFits<uint16_t>(EventVal, "Numeric event key ID"));
    Entry.ANSICode = ulittle16_t(EventVal);
    writeObject(Entry);
    return Error::success();
  }

  StringRef Str = Obj.Event.getString();
  bool IsWide;
  stripQuotes(Str, IsWide);

  if (Str.size() == 0 || Str.size() > 2)
    return createAccError(
        "Accelerator string events should have length 1 or 2");

  if (Str[0] == '^') {
    if (Str.size() == 1)
      return createAccError("No character following '^' in accelerator event");
    if (IsVirtKey)
      return createAccError(
          "VIRTKEY accelerator events can't be preceded by '^'");

    char Ch = Str[1];
    if (Ch >= 'a' && Ch <= 'z')
      Entry.ANSICode = ulittle16_t(Ch - 'a' + 1);
    else if (Ch >= 'A' && Ch <= 'Z')
      Entry.ANSICode = ulittle16_t(Ch - 'A' + 1);
    else
      return createAccError("Control character accelerator event should be"
                            " alphabetic");

    writeObject(Entry);
    return Error::success();
  }

  if (Str.size() == 2)
    return createAccError("Event string should be one-character, possibly"
                          " preceded by '^'");

  uint8_t EventCh = Str[0];
  // The original tool just warns in this situation. We chose to fail.
  if (IsVirtKey && !isalnum(EventCh))
    return createAccError("Non-alphanumeric characters cannot describe virtual"
                          " keys");
  if (EventCh > 0x7F)
    return createAccError("Non-ASCII description of accelerator");

  if (IsVirtKey)
    EventCh = toupper(EventCh);
  Entry.ANSICode = ulittle16_t(EventCh);
  writeObject(Entry);
  return Error::success();
}

Error ResourceFileWriter::writeAcceleratorsBody(const RCResource *Base) {
  auto *Res = cast<AcceleratorsResource>(Base);
  size_t AcceleratorId = 0;
  for (auto &Acc : Res->Accelerators) {
    ++AcceleratorId;
    RETURN_IF_ERROR(
        writeSingleAccelerator(Acc, AcceleratorId == Res->Accelerators.size()));
  }
  return Error::success();
}

// --- BitmapResource helpers. --- //

Error ResourceFileWriter::writeBitmapBody(const RCResource *Base) {
  StringRef Filename = cast<BitmapResource>(Base)->BitmapLoc;
  bool IsLong;
  stripQuotes(Filename, IsLong);

  auto File = loadFile(Filename);
  if (!File)
    return File.takeError();

  StringRef Buffer = (*File)->getBuffer();

  // Skip the 14 byte BITMAPFILEHEADER.
  constexpr size_t BITMAPFILEHEADER_size = 14;
  if (Buffer.size() < BITMAPFILEHEADER_size || Buffer[0] != 'B' ||
      Buffer[1] != 'M')
    return Params.RcMode
               ? make_error<RcMessageError>(2170, "bitmap file " + Filename +
                                                      " is not in 3.00 format")
               : createError("Incorrect bitmap file.");

  *FS << Buffer.substr(BITMAPFILEHEADER_size);
  return Error::success();
}

// --- CursorResource and IconResource helpers. --- //

// ICONRESDIR structure. Describes a single icon in resource group.
//
// Ref: msdn.microsoft.com/en-us/library/windows/desktop/ms648016.aspx
struct IconResDir {
  uint8_t Width;
  uint8_t Height;
  uint8_t ColorCount;
  uint8_t Reserved;
};

// CURSORDIR structure. Describes a single cursor in resource group.
//
// Ref: msdn.microsoft.com/en-us/library/windows/desktop/ms648011(v=vs.85).aspx
struct CursorDir {
  ulittle16_t Width;
  ulittle16_t Height;
};

// RESDIRENTRY structure, stripped from the last item. Stripping made
// for compatibility with RESDIR.
//
// Ref: msdn.microsoft.com/en-us/library/windows/desktop/ms648026(v=vs.85).aspx
struct ResourceDirEntryStart {
  union {
    CursorDir Cursor; // Used in CURSOR resources.
    IconResDir Icon;  // Used in .ico and .cur files, and ICON resources.
  };
  ulittle16_t Planes;   // HotspotX (.cur files but not CURSOR resource).
  ulittle16_t BitCount; // HotspotY (.cur files but not CURSOR resource).
  ulittle32_t Size;
  // ulittle32_t ImageOffset;  // Offset to image data (ICONDIRENTRY only).
  // ulittle16_t IconID;       // Resource icon ID (RESDIR only).
};

// BITMAPINFOHEADER structure. Describes basic information about the bitmap
// being read.
//
// Ref: msdn.microsoft.com/en-us/library/windows/desktop/dd183376(v=vs.85).aspx
struct BitmapInfoHeader {
  ulittle32_t Size;
  ulittle32_t Width;
  ulittle32_t Height;
  ulittle16_t Planes;
  ulittle16_t BitCount;
  ulittle32_t Compression;
  ulittle32_t SizeImage;
  ulittle32_t XPelsPerMeter;
  ulittle32_t YPelsPerMeter;
  ulittle32_t ClrUsed;
  ulittle32_t ClrImportant;
};

// Group icon directory header. Called ICONDIR in .ico/.cur files and
// NEWHEADER in .res files.
//
// Ref: msdn.microsoft.com/en-us/library/windows/desktop/ms648023(v=vs.85).aspx
struct GroupIconDir {
  ulittle16_t Reserved; // Always 0.
  ulittle16_t ResType;  // 1 for icons, 2 for cursors.
  ulittle16_t ResCount; // Number of items.
};

enum class IconCursorGroupType { Icon, Cursor };

class SingleIconCursorResource : public RCResource {
public:
  IconCursorGroupType Type;
  const ResourceDirEntryStart &Header;
  ArrayRef<uint8_t> Image;
  bool HasHotspot;

  SingleIconCursorResource(IconCursorGroupType ResourceType,
                           const ResourceDirEntryStart &HeaderEntry,
                           ArrayRef<uint8_t> ImageData, uint16_t Flags,
                           bool HasHotspot)
      : RCResource(Flags), Type(ResourceType), Header(HeaderEntry),
        Image(ImageData), HasHotspot(HasHotspot) {}

  Twine getResourceTypeName() const override { return "Icon/cursor image"; }
  IntOrString getResourceType() const override {
    return Type == IconCursorGroupType::Icon ? RkSingleIcon : RkSingleCursor;
  }
  ResourceKind getKind() const override { return RkSingleCursorOrIconRes; }
  static bool classof(const RCResource *Res) {
    return Res->getKind() == RkSingleCursorOrIconRes;
  }
};

class IconCursorGroupResource : public RCResource {
public:
  IconCursorGroupType Type;
  GroupIconDir Header;
  std::vector<ResourceDirEntryStart> ItemEntries;

  IconCursorGroupResource(IconCursorGroupType ResourceType,
                          const GroupIconDir &HeaderData,
                          std::vector<ResourceDirEntryStart> &&Entries)
      : Type(ResourceType), Header(HeaderData),
        ItemEntries(std::move(Entries)) {}

  Twine getResourceTypeName() const override { return "Icon/cursor group"; }
  IntOrString getResourceType() const override {
    return Type == IconCursorGroupType::Icon ? RkIconGroup : RkCursorGroup;
  }
  ResourceKind getKind() const override { return RkCursorOrIconGroupRes; }
  static bool classof(const RCResource *Res) {
    return Res->getKind() == RkCursorOrIconGroupRes;
  }
};

Error ResourceFileWriter::writeSingleIconOrCursorBody(const RCResource *Base) {
  auto *Res = cast<SingleIconCursorResource>(Base);
  if (Res->HasHotspot) {
    // In case of cursors, two WORDS are appended to the beginning
    // of the resource: HotspotX (Planes in RESDIRENTRY),
    // and HotspotY (BitCount).
    //
    // Ref: msdn.microsoft.com/en-us/library/windows/desktop/ms648026.aspx
    //  (Remarks section).
    writeObject(Res->Header.Planes);
    writeObject(Res->Header.BitCount);
  }

  writeObject(Res->Image);
  return Error::success();
}

Error ResourceFileWriter::writeIconOrCursorGroupBody(const RCResource *Base) {
  auto *Res = cast<IconCursorGroupResource>(Base);
  writeObject(Res->Header);
  for (auto Item : Res->ItemEntries) {
    writeObject(Item);
    writeInt(IconCursorID++);
  }
  return Error::success();
}

Error ResourceFileWriter::visitSingleIconOrCursor(const RCResource *Res) {
  return writeResource(Res, &ResourceFileWriter::writeSingleIconOrCursorBody);
}

Error ResourceFileWriter::visitIconOrCursorGroup(const RCResource *Res) {
  return writeResource(Res, &ResourceFileWriter::writeIconOrCursorGroupBody);
}

Error ResourceFileWriter::visitIconOrCursorResource(const RCResource *Base) {
  IconCursorGroupType Type;
  StringRef FileStr;
  IntOrString ResName = Base->ResName;

  if (auto *IconRes = dyn_cast<IconResource>(Base)) {
    FileStr = IconRes->IconLoc;
    Type = IconCursorGroupType::Icon;
  } else {
    auto *CursorRes = cast<CursorResource>(Base);
    FileStr = CursorRes->CursorLoc;
    Type = IconCursorGroupType::Cursor;
  }

  bool IsLong;
  stripQuotes(FileStr, IsLong);
  auto File = loadFile(FileStr);

  if (!File)
    return File.takeError();

  BinaryStreamReader Reader((*File)->getBuffer(), llvm::endianness::little);

  // Read the file headers.
  //   - At the beginning, ICONDIR/NEWHEADER header.
  //   - Then, a number of RESDIR headers follow. These contain offsets
  //       to data.
  const GroupIconDir *Header;

  auto NotIcon = [&]() {
    return make_error<RcMessageError>(2175, "resource file " + FileStr +
                                                " is not in 3.00 format");
  };
  if (Params.RcMode && Reader.bytesRemaining() < sizeof(*Header))
    return NotIcon();
  RETURN_IF_ERROR(Reader.readObject(Header));
  if (Header->Reserved != 0)
    return Params.RcMode
               ? NotIcon()
               : createError(
                     "Incorrect icon/cursor Reserved field; should be 0.");
  uint16_t NeededType = Type == IconCursorGroupType::Icon ? 1 : 2;
  // openrt RC-MESSAGES: rc.exe takes the other kind of file too; its kind
  // gives the form of the data, the statement the resource types.
  IconCursorGroupType FileType = Type;
  if (Params.RcMode && Header->ResType != NeededType) {
    if (Header->ResType != 1 && Header->ResType != 2)
      return NotIcon();
    FileType = Header->ResType == 1 ? IconCursorGroupType::Icon
                                    : IconCursorGroupType::Cursor;
  } else if (Header->ResType != NeededType)
    return createError("Incorrect icon/cursor ResType field; should be " +
                       Twine(NeededType) + ".");

  uint16_t NumItems = Header->ResCount;

  // Read single ico/cur headers.
  std::vector<ResourceDirEntryStart> ItemEntries;
  ItemEntries.reserve(NumItems);
  std::vector<uint32_t> ItemOffsets(NumItems);
  for (size_t ID = 0; ID < NumItems; ++ID) {
    const ResourceDirEntryStart *Object;
    RETURN_IF_ERROR(Reader.readObject(Object));
    ItemEntries.push_back(*Object);
    RETURN_IF_ERROR(Reader.readInteger(ItemOffsets[ID]));
  }

  // Now write each icon/cursors one by one. At first, all the contents
  // without ICO/CUR header. This is described by SingleIconCursorResource.
  for (size_t ID = 0; ID < NumItems; ++ID) {
    // Load the fragment of file.
    Reader.setOffset(ItemOffsets[ID]);
    ArrayRef<uint8_t> Image;
    RETURN_IF_ERROR(Reader.readArray(Image, ItemEntries[ID].Size));
    SingleIconCursorResource SingleRes(Type, ItemEntries[ID], Image,
                                       Base->MemoryFlags,
                                       FileType == IconCursorGroupType::Cursor);
    SingleRes.setName(IconCursorID + ID);
    RETURN_IF_ERROR(visitSingleIconOrCursor(&SingleRes));
  }

  // Now, write all the headers concatenated into a separate resource.
  for (size_t ID = 0; ID < NumItems; ++ID) {
    // We need to rewrite the cursor headers, and fetch actual values
    // for Planes/BitCount.
    const auto &OldHeader = ItemEntries[ID];
    ResourceDirEntryStart NewHeader = OldHeader;

    if (FileType == IconCursorGroupType::Cursor) {
      NewHeader.Cursor.Width = OldHeader.Icon.Width;
      // Each cursor in fact stores two bitmaps, one under another.
      // Height provided in cursor definition describes the height of the
      // cursor, whereas the value existing in resource definition describes
      // the height of the bitmap. Therefore, we need to double this height.
      NewHeader.Cursor.Height = OldHeader.Icon.Height * 2;

      // Two WORDs were written at the beginning of the resource (hotspot
      // location). This is reflected in Size field.
      NewHeader.Size += 2 * sizeof(uint16_t);
    }

    // Now, we actually need to read the bitmap header to find
    // the number of planes and the number of bits per pixel.
    Reader.setOffset(ItemOffsets[ID]);
    const BitmapInfoHeader *BMPHeader;
    RETURN_IF_ERROR(Reader.readObject(BMPHeader));
    if (BMPHeader->Size == sizeof(BitmapInfoHeader)) {
      NewHeader.Planes = BMPHeader->Planes;
      NewHeader.BitCount = BMPHeader->BitCount;
    } else {
      // A PNG .ico file.
      // https://blogs.msdn.microsoft.com/oldnewthing/20101022-00/?p=12473
      // "The image must be in 32bpp"
      NewHeader.Planes = 1;
      // rc.exe keeps the bit count of the file's header.
      if (!Params.RcMode)
        NewHeader.BitCount = 32;
    }

    ItemEntries[ID] = NewHeader;
  }

  IconCursorGroupResource HeaderRes(Type, *Header, std::move(ItemEntries));
  HeaderRes.setName(ResName);
  if (Base->MemoryFlags & MfPreload) {
    HeaderRes.MemoryFlags |= MfPreload;
    HeaderRes.MemoryFlags &= ~MfPure;
  }
  RETURN_IF_ERROR(visitIconOrCursorGroup(&HeaderRes));

  return Error::success();
}

// --- DialogResource helpers. --- //

Error ResourceFileWriter::writeSingleDialogControl(const Control &Ctl,
                                                   bool IsExtended) {
  // Each control should be aligned to DWORD.
  padStream(sizeof(uint32_t));

  auto TypeInfo = Control::SupportedCtls.lookup(Ctl.Type);
  IntWithNotMask CtlStyle(TypeInfo.Style);
  CtlStyle |= Ctl.Style.value_or(RCInt(0));
  uint32_t CtlExtStyle = Ctl.ExtStyle.value_or(0);

  // DIALOG(EX) item header prefix.
  if (!IsExtended) {
    struct {
      ulittle32_t Style;
      ulittle32_t ExtStyle;
    } Prefix{ulittle32_t(CtlStyle.getValue()), ulittle32_t(CtlExtStyle)};
    writeObject(Prefix);
  } else {
    struct {
      ulittle32_t HelpID;
      ulittle32_t ExtStyle;
      ulittle32_t Style;
    } Prefix{ulittle32_t(Ctl.HelpID.value_or(0)), ulittle32_t(CtlExtStyle),
             ulittle32_t(CtlStyle.getValue())};
    writeObject(Prefix);
  }

  // Common fixed-length part.
  RETURN_IF_RANGE_ERROR(checkSignedNumberFits<int16_t>(
      Ctl.X, "Dialog control x-coordinate", true));
  RETURN_IF_RANGE_ERROR(checkSignedNumberFits<int16_t>(
      Ctl.Y, "Dialog control y-coordinate", true));
  RETURN_IF_RANGE_ERROR(
      checkSignedNumberFits<int16_t>(Ctl.Width, "Dialog control width", false));
  RETURN_IF_RANGE_ERROR(checkSignedNumberFits<int16_t>(
      Ctl.Height, "Dialog control height", false));
  struct {
    ulittle16_t X;
    ulittle16_t Y;
    ulittle16_t Width;
    ulittle16_t Height;
  } Middle{ulittle16_t(Ctl.X), ulittle16_t(Ctl.Y), ulittle16_t(Ctl.Width),
           ulittle16_t(Ctl.Height)};
  writeObject(Middle);

  // ID; it's 16-bit in DIALOG and 32-bit in DIALOGEX.
  if (!IsExtended) {
    // It's common to use -1, i.e. UINT32_MAX, for controls one doesn't
    // want to refer to later.
    if (Ctl.ID != static_cast<uint32_t>(-1))
      RETURN_IF_RANGE_ERROR(checkNumberFits<uint16_t>(
          Ctl.ID, "Control ID in simple DIALOG resource"));
    writeInt<uint16_t>(Ctl.ID);
  } else {
    writeInt<uint32_t>(Ctl.ID);
  }

  // Window class - either 0xFFFF + 16-bit integer or a string.
  RETURN_IF_ERROR(writeIntOrString(Ctl.Class));

  // Element caption/reference ID. ID is preceded by 0xFFFF.
  RETURN_IF_RANGE_ERROR(checkIntOrString(Ctl.Title, "Control reference ID"));
  RETURN_IF_ERROR(writeIntOrString(Ctl.Title));

  // # bytes of extra creation data count, and the data.
  if (Ctl.ExtraData.empty()) {
    writeInt<uint16_t>(0);
    return Error::success();
  }
  uint64_t SizeLoc = writeInt<uint16_t>(0);
  uint64_t DataLoc = tell();
  RETURN_IF_ERROR(writeData(Ctl.ExtraData));
  writeObjectAt(ulittle16_t(tell() - DataLoc), SizeLoc);

  return Error::success();
}

Error ResourceFileWriter::writeDialogBody(const RCResource *Base) {
  auto *Res = cast<DialogResource>(Base);

  // Default style: WS_POPUP | WS_BORDER | WS_SYSMENU.
  const uint32_t DefaultStyle = 0x80880000;
  const uint32_t StyleFontFlag = 0x40;
  const uint32_t StyleCaptionFlag = 0x00C00000;

  uint32_t UsedStyle = ObjectData.Style.value_or(DefaultStyle);
  if (ObjectData.Font)
    UsedStyle |= StyleFontFlag;
  else
    UsedStyle &= ~StyleFontFlag;

  // Actually, in case of empty (but existent) caption, the examined field
  // is equal to "\"\"". That's why empty captions are still noticed.
  if (ObjectData.Caption != "")
    UsedStyle |= StyleCaptionFlag;

  const uint16_t DialogExMagic = 0xFFFF;
  uint32_t ExStyle = ObjectData.ExStyle.value_or(0);

  // Write DIALOG(EX) header prefix. These are pretty different.
  if (!Res->IsExtended) {
    // We cannot let the higher word of DefaultStyle be equal to 0xFFFF.
    // In such a case, whole object (in .res file) is equivalent to a
    // DIALOGEX. It might lead to access violation/segmentation fault in
    // resource readers. For example,
    //   1 DIALOG 0, 0, 0, 65432
    //   STYLE 0xFFFF0001 {}
    // would be compiled to a DIALOGEX with 65432 controls.
    if ((UsedStyle >> 16) == DialogExMagic && !Params.RcMode)
      return createError("16 higher bits of DIALOG resource style cannot be"
                         " equal to 0xFFFF");

    struct {
      ulittle32_t Style;
      ulittle32_t ExtStyle;
    } Prefix{ulittle32_t(UsedStyle),
             ulittle32_t(ExStyle)};

    writeObject(Prefix);
  } else {
    struct {
      ulittle16_t Version;
      ulittle16_t Magic;
      ulittle32_t HelpID;
      ulittle32_t ExtStyle;
      ulittle32_t Style;
    } Prefix{ulittle16_t(1), ulittle16_t(DialogExMagic),
             ulittle32_t(Res->HelpID), ulittle32_t(ExStyle), ulittle32_t(UsedStyle)};

    writeObject(Prefix);
  }

  // Now, a common part. First, fixed-length fields.
  RETURN_IF_ERROR(checkNumberFits<uint16_t>(Res->Controls.size(),
                                            "Number of dialog controls"));
  RETURN_IF_RANGE_ERROR(
      checkSignedNumberFits<int16_t>(Res->X, "Dialog x-coordinate", true));
  RETURN_IF_RANGE_ERROR(
      checkSignedNumberFits<int16_t>(Res->Y, "Dialog y-coordinate", true));
  RETURN_IF_RANGE_ERROR(
      checkSignedNumberFits<int16_t>(Res->Width, "Dialog width", false));
  RETURN_IF_RANGE_ERROR(
      checkSignedNumberFits<int16_t>(Res->Height, "Dialog height", false));
  struct {
    ulittle16_t Count;
    ulittle16_t PosX;
    ulittle16_t PosY;
    ulittle16_t DialogWidth;
    ulittle16_t DialogHeight;
  } Middle{ulittle16_t(Res->Controls.size()), ulittle16_t(Res->X),
           ulittle16_t(Res->Y), ulittle16_t(Res->Width),
           ulittle16_t(Res->Height)};
  writeObject(Middle);

  // MENU field.
  if (Params.RcMode && !ObjectData.Menu.isInt()) {
    RETURN_IF_ERROR(writeRawName(ObjectData.Menu.getString(), /*Upper=*/false));
  } else {
    RETURN_IF_ERROR(writeIntOrString(ObjectData.Menu));
  }

  // Window CLASS field.
  RETURN_IF_ERROR(writeIntOrString(ObjectData.Class));

  // Window title or a single word equal to 0.
  RETURN_IF_ERROR(writeCString(ObjectData.Caption));

  // If there *is* a window font declared, output its data.
  auto &Font = ObjectData.Font;
  if (Font) {
    writeInt<uint16_t>(Font->Size);
    // Additional description occurs only in DIALOGEX.
    if (Res->IsExtended) {
      writeInt<uint16_t>(Font->Weight);
      writeInt<uint8_t>(Font->IsItalic);
      writeInt<uint8_t>(Font->Charset);
    }
    RETURN_IF_ERROR(writeCString(Font->Typeface));
  }

  auto handleCtlError = [&](Error &&Err, const Control &Ctl) -> Error {
    if (!Err)
      return Error::success();
    if (Params.RcMode)
      return std::move(Err);
    return joinErrors(createError("Error in " + Twine(Ctl.Type) +
                                  " control  (ID " + Twine(Ctl.ID) + "):"),
                      std::move(Err));
  };

  for (auto &Ctl : Res->Controls)
    RETURN_IF_ERROR(
        handleCtlError(writeSingleDialogControl(Ctl, Res->IsExtended), Ctl));

  return Error::success();
}

// --- HTMLResource helpers. --- //

Error ResourceFileWriter::writeHTMLBody(const RCResource *Base) {
  return appendFile(cast<HTMLResource>(Base)->HTMLLoc);
}

// --- MenuResource helpers. --- //

Error ResourceFileWriter::writeMenuDefinition(
    const std::unique_ptr<MenuDefinition> &Def, uint16_t Flags) {
  // https://learn.microsoft.com/en-us/windows/win32/api/winuser/ns-winuser-menuitemtemplate
  assert(Def);
  const MenuDefinition *DefPtr = Def.get();

  if (auto *MenuItemPtr = dyn_cast<MenuItem>(DefPtr)) {
    writeInt<uint16_t>(Flags);
    // Some resource files use -1, i.e. UINT32_MAX, for empty menu items.
    if (MenuItemPtr->Id != static_cast<uint32_t>(-1))
      RETURN_IF_RANGE_ERROR(
          checkNumberFits<uint16_t>(MenuItemPtr->Id, "MENUITEM action ID"));
    writeInt<uint16_t>(MenuItemPtr->Id);
    RETURN_IF_ERROR(writeCString(MenuItemPtr->Name));
    return Error::success();
  }

  if (isa<MenuSeparator>(DefPtr)) {
    writeInt<uint16_t>(Flags);
    writeInt<uint32_t>(0);
    return Error::success();
  }

  auto *PopupPtr = cast<PopupItem>(DefPtr);
  writeInt<uint16_t>(Flags);
  RETURN_IF_ERROR(writeCString(PopupPtr->Name));
  return writeMenuDefinitionList(PopupPtr->SubItems);
}

Error ResourceFileWriter::writeMenuExDefinition(
    const std::unique_ptr<MenuDefinition> &Def, uint16_t Flags) {
  // https://learn.microsoft.com/en-us/windows/win32/menurc/menuex-template-item
  assert(Def);
  const MenuDefinition *DefPtr = Def.get();

  padStream(sizeof(uint32_t));
  if (auto *MenuItemPtr = dyn_cast<MenuExItem>(DefPtr)) {
    writeInt<uint32_t>(MenuItemPtr->Type);
    writeInt<uint32_t>(MenuItemPtr->State);
    writeInt<uint32_t>(MenuItemPtr->Id);
    writeInt<uint16_t>(Flags);
    padStream(sizeof(uint16_t));
    RETURN_IF_ERROR(writeCString(MenuItemPtr->Name));
    // openrt RC-MESSAGES: rc.exe pads after the name, also the last one and
    // before the help id of a popup.
    if (Params.RcMode)
      padStream(sizeof(uint32_t));
    return Error::success();
  }

  auto *PopupPtr = cast<PopupExItem>(DefPtr);
  writeInt<uint32_t>(PopupPtr->Type);
  writeInt<uint32_t>(PopupPtr->State);
  writeInt<uint32_t>(PopupPtr->Id);
  writeInt<uint16_t>(Flags);
  padStream(sizeof(uint16_t));
  RETURN_IF_ERROR(writeCString(PopupPtr->Name));
  if (Params.RcMode)
    padStream(sizeof(uint32_t));
  writeInt<uint32_t>(PopupPtr->HelpId);
  return writeMenuExDefinitionList(PopupPtr->SubItems);
}

Error ResourceFileWriter::writeMenuDefinitionList(
    const MenuDefinitionList &List) {
  for (auto &Def : List.Definitions) {
    uint16_t Flags = Def->getResFlags();
    // Last element receives an additional 0x80 flag.
    const uint16_t LastElementFlag = 0x0080;
    if (&Def == &List.Definitions.back())
      Flags |= LastElementFlag;

    RETURN_IF_ERROR(writeMenuDefinition(Def, Flags));
  }
  return Error::success();
}

Error ResourceFileWriter::writeMenuExDefinitionList(
    const MenuDefinitionList &List) {
  for (auto &Def : List.Definitions) {
    uint16_t Flags = Def->getResFlags();
    // Last element receives an additional 0x80 flag.
    const uint16_t LastElementFlag = 0x0080;
    if (&Def == &List.Definitions.back())
      Flags |= LastElementFlag;

    RETURN_IF_ERROR(writeMenuExDefinition(Def, Flags));
  }
  return Error::success();
}

Error ResourceFileWriter::writeMenuBody(const RCResource *Base) {
  // At first, MENUHEADER structure. In fact, these are two WORDs equal to 0.
  // Ref: msdn.microsoft.com/en-us/library/windows/desktop/ms648018.aspx
  writeInt<uint32_t>(0);

  return writeMenuDefinitionList(cast<MenuResource>(Base)->Elements);
}

Error ResourceFileWriter::writeMenuExBody(const RCResource *Base) {
  // At first, MENUEX_TEMPLATE_HEADER structure.
  // Ref:
  // https://learn.microsoft.com/en-us/windows/win32/menurc/menuex-template-header
  writeInt<uint16_t>(1);
  writeInt<uint16_t>(4);
  writeInt<uint32_t>(0);

  return writeMenuExDefinitionList(cast<MenuExResource>(Base)->Elements);
}

// --- StringTableResource helpers. --- //

class BundleResource : public RCResource {
public:
  using BundleType = ResourceFileWriter::StringTableInfo::Bundle;
  BundleType Bundle;

  BundleResource(const BundleType &StrBundle)
      : RCResource(StrBundle.MemoryFlags), Bundle(StrBundle) {}
  IntOrString getResourceType() const override { return 6; }

  ResourceKind getKind() const override { return RkStringTableBundle; }
  static bool classof(const RCResource *Res) {
    return Res->getKind() == RkStringTableBundle;
  }
  Twine getResourceTypeName() const override { return "STRINGTABLE"; }
};

Error ResourceFileWriter::visitStringTableBundle(const RCResource *Res) {
  return writeResource(Res, &ResourceFileWriter::writeStringTableBundleBody);
}

Error ResourceFileWriter::insertStringIntoBundle(
    StringTableInfo::Bundle &Bundle, uint16_t StringID,
    const std::vector<StringRef> &String) {
  uint16_t StringLoc = StringID & 15;
  // openrt RC-MESSAGES: the parser of the rc mode has reported it.
  if (Bundle.Data[StringLoc] && Params.RcMode)
    return Error::success();
  if (Bundle.Data[StringLoc])
    return createError("Multiple STRINGTABLE strings located under ID " +
                       Twine(StringID));
  Bundle.Data[StringLoc] = String;
  return Error::success();
}

Error ResourceFileWriter::writeStringTableBundleBody(const RCResource *Base) {
  auto *Res = cast<BundleResource>(Base);
  for (size_t ID = 0; ID < Res->Bundle.Data.size(); ++ID) {
    // The string format is a tiny bit different here. We
    // first output the size of the string, and then the string itself
    // (which is not null-terminated).
    SmallVector<UTF16, 128> Data;
    if (Res->Bundle.Data[ID]) {
      bool IsLongString;
      for (StringRef S : *Res->Bundle.Data[ID])
        RETURN_IF_ERROR(
            processString(S, NullHandlingMethod::CutAtDoubleNull, IsLongString,
                          Data, Params.codePageAt(S), -1, Params.columnAt(S),
                          Params.LineBreakMarkers, Params.escapeCodePageAt(S)));
      if (AppendNull)
        Data.push_back('\0');
    }
    RETURN_IF_ERROR(
        checkNumberFits<uint16_t>(Data.size(), "STRINGTABLE string size"));
    writeInt<uint16_t>(Data.size());
    for (auto Char : Data)
      writeInt(Char);
  }
  return Error::success();
}

Error ResourceFileWriter::dumpAllStringTables() {
  for (auto Key : StringTableData.BundleList) {
    auto Iter = StringTableData.BundleData.find(Key);
    assert(Iter != StringTableData.BundleData.end());

    // For a moment, revert the context info to moment of bundle declaration.
    ContextKeeper RAII(this);
    ObjectData = Iter->second.DeclTimeInfo;

    BundleResource Res(Iter->second);
    // Bundle #(k+1) contains keys [16k, 16k + 15].
    Res.setName(Key.first + 1);
    RETURN_IF_ERROR(visitStringTableBundle(&Res));
  }
  return Error::success();
}

// --- UserDefinedResource helpers. --- //

Error ResourceFileWriter::writeUserDefinedBody(const RCResource *Base) {
  auto *Res = cast<UserDefinedResource>(Base);

  if (Res->IsFileResource) {
    // openrt RC-MESSAGES: an animated cursor (21) or icon (22) is checked.
    if (Params.RcMode && Res->Type.isInt() &&
        (Res->Type.getInt() == 21 || Res->Type.getInt() == 22)) {
      StringRef Name = Res->FileLoc;
      bool IsLong;
      stripQuotes(Name, IsLong);
      auto File = loadFile(Name);
      if (!File)
        return File.takeError();
      if (!(*File)->getBuffer().starts_with("RIFF"))
        return make_error<RcMessageError>(
            2173,
            "file " + Name + " is not a valid animated cursor/icon RIFF file");
    }
    // An image on its own (1, 3) has to be in a format of Windows 2, with
    // anything else this error.
    if (Params.RcMode && Res->Type.isInt() &&
        (Res->Type.getInt() == 1 || Res->Type.getInt() == 3)) {
      StringRef Name = Res->FileLoc;
      bool IsLong;
      stripQuotes(Name, IsLong);
      auto File = loadFile(Name);
      if (!File)
        return File.takeError();
      return make_error<RcMessageError>(2169, "resource file " + Name +
                                                  " is not in 2.03 format");
    }
    return appendFile(Res->FileLoc);
  }

  return writeData(Res->Contents);
}

Error ResourceFileWriter::writeData(const std::vector<IntOrString> &Contents) {
  for (auto &Elem : Contents) {
    if (Elem.isInt()) {
      RETURN_IF_RANGE_ERROR(
          checkRCInt(Elem.getInt(), "Number in user-defined resource"));
      writeRCInt(Elem.getInt());
      continue;
    }

    SmallVector<UTF16, 128> ProcessedString;
    bool IsLongString;
    RETURN_IF_ERROR(processString(
        Elem.getString(), NullHandlingMethod::UserResource, IsLongString,
        ProcessedString, Params.codePageAt(Elem.getString()),
        Params.narrowCodePageAt(Elem.getString()),
        Params.columnAt(Elem.getString()), Params.LineBreakMarkers,
        Params.escapeCodePageAt(Elem.getString())));

    for (auto Ch : ProcessedString) {
      if (IsLongString) {
        writeInt(Ch);
        continue;
      }

      RETURN_IF_ERROR(checkNumberFits<uint8_t>(
          Ch, "Character in narrow string in user-defined resource"));
      writeInt<uint8_t>(Ch);
    }
  }

  return Error::success();
}

// --- VersionInfoResourceResource helpers. --- //

Error ResourceFileWriter::writeVersionInfoBlock(const VersionInfoBlock &Blk) {
  // Output the header if the block has name.
  bool OutputHeader = Blk.Name != "";
  uint64_t LengthLoc;

  padStream(sizeof(uint32_t));
  if (OutputHeader && Params.RcMode) {
    LengthLoc = tell();
    RETURN_IF_ERROR(
        writeVersionInfoEntry(Blk.Name, Blk.Values, Blk.HasPrecedingComma));
  } else if (OutputHeader) {
    LengthLoc = writeInt<uint16_t>(0);
    writeInt<uint16_t>(0);
    writeInt<uint16_t>(1); // true
    RETURN_IF_ERROR(writeCString(Blk.Name));
    padStream(sizeof(uint32_t));
  }

  for (const std::unique_ptr<VersionInfoStmt> &Item : Blk.Stmts) {
    VersionInfoStmt *ItemPtr = Item.get();

    if (auto *BlockPtr = dyn_cast<VersionInfoBlock>(ItemPtr)) {
      RETURN_IF_ERROR(writeVersionInfoBlock(*BlockPtr));
      continue;
    }

    auto *ValuePtr = cast<VersionInfoValue>(ItemPtr);
    RETURN_IF_ERROR(writeVersionInfoValue(*ValuePtr));
  }

  if (OutputHeader) {
    uint64_t CurLoc = tell();
    writeObjectAt(ulittle16_t(CurLoc - LengthLoc), LengthLoc);
  }

  return Error::success();
}

// openrt RC-MESSAGES: a VALUE, or a BLOCK without what is in it, as rc.exe
// writes it (observed). Integers and strings may be mixed (the type is 1 with
// strings only). A string with no comma before it counts one less and goes
// over the word before it if that is 0 (the null character or padding of what
// comes before); an empty string is nothing.
Error ResourceFileWriter::writeVersionInfoEntry(
    StringRef Key, const std::vector<IntOrString> &Values,
    const BitVector &HasComma) {
  SmallVector<uint8_t, 128> Buf(6);
  auto AddWord = [&](uint16_t W) {
    Buf.push_back(W & 0xFF);
    Buf.push_back(W >> 8);
  };
  for (UTF16 C : decodeString(Key))
    AddWord(C);
  AddWord(0);
  while (Buf.size() % 4)
    Buf.push_back(0);
  bool IsText = true;
  uint16_t Length = 0;
  for (size_t I = 0; I != Values.size(); ++I) {
    if (Values[I].isInt()) {
      RCInt V = Values[I].getInt();
      AddWord(uint32_t(V) & 0xFFFF);
      if (V.isLong())
        AddWord(uint32_t(V) >> 16);
      Length += V.isLong() ? 4 : 2;
      IsText = false;
      continue;
    }
    StringRef Str = Values[I].getString();
    SmallVector<UTF16, 128> Chars;
    bool IsLongString;
    RETURN_IF_ERROR(
        processString(Str, NullHandlingMethod::CutAtDoubleNull, IsLongString,
                      Chars, Params.codePageAt(Str), -1, Params.columnAt(Str),
                      Params.LineBreakMarkers, Params.escapeCodePageAt(Str)));
    if (Chars.empty())
      continue;
    if (!HasComma[unsigned(I)]) {
      --Length;
      if (!Buf.end()[-1] && !Buf.end()[-2])
        Buf.truncate(Buf.size() - 2);
    }
    Length += uint16_t(Chars.size() + 1);
    for (UTF16 C : Chars) {
      if (!C)
        break;
      AddWord(C);
    }
    AddWord(0);
  }
  support::endian::write16le(&Buf[0], uint16_t(Buf.size()));
  support::endian::write16le(&Buf[2], Length);
  support::endian::write16le(&Buf[4], IsText);
  writeObject(ArrayRef<uint8_t>(Buf));
  return Error::success();
}

Error ResourceFileWriter::writeVersionInfoValue(const VersionInfoValue &Val) {
  // rc has a peculiar algorithm to output VERSIONINFO VALUEs. Each VALUE
  // is a mapping from the key (string) to the value (a sequence of ints or
  // a sequence of strings).
  //
  // If integers are to be written: width of each integer written depends on
  // whether it's been declared 'long' (it's DWORD then) or not (it's WORD).
  // ValueLength defined in structure referenced below is then the total
  // number of bytes taken by these integers.
  //
  // If strings are to be written: characters are always WORDs.
  // Moreover, '\0' character is written after the last string, and between
  // every two strings separated by comma (if strings are not comma-separated,
  // they're simply concatenated). ValueLength is equal to the number of WORDs
  // written (that is, half of the bytes written).
  //
  // Ref: msdn.microsoft.com/en-us/library/windows/desktop/ms646994.aspx
  if (Params.RcMode) {
    padStream(sizeof(uint32_t));
    return writeVersionInfoEntry(Val.Key, Val.Values, Val.HasPrecedingComma);
  }

  bool HasStrings = false, HasInts = false;
  for (auto &Item : Val.Values)
    (Item.isInt() ? HasInts : HasStrings) = true;

  assert((HasStrings || HasInts) && "VALUE must have at least one argument");
  if (HasStrings && HasInts)
    return createError(Twine("VALUE ") + Val.Key +
                       " cannot contain both strings and integers");

  padStream(sizeof(uint32_t));
  auto LengthLoc = writeInt<uint16_t>(0);
  auto ValLengthLoc = writeInt<uint16_t>(0);
  writeInt<uint16_t>(HasStrings);
  RETURN_IF_ERROR(writeCString(Val.Key));
  padStream(sizeof(uint32_t));

  auto DataLoc = tell();
  for (size_t Id = 0; Id < Val.Values.size(); ++Id) {
    auto &Item = Val.Values[Id];
    if (Item.isInt()) {
      auto Value = Item.getInt();
      RETURN_IF_RANGE_ERROR(checkRCInt(Value, "VERSIONINFO integer value"));
      writeRCInt(Value);
      continue;
    }

    bool WriteTerminator =
        Id == Val.Values.size() - 1 || Val.HasPrecedingComma[Id + 1];
    RETURN_IF_ERROR(writeCString(Item.getString(), WriteTerminator));
  }

  auto CurLoc = tell();
  auto ValueLength = CurLoc - DataLoc;
  if (HasStrings) {
    assert(ValueLength % 2 == 0);
    ValueLength /= 2;
  }
  writeObjectAt(ulittle16_t(CurLoc - LengthLoc), LengthLoc);
  writeObjectAt(ulittle16_t(ValueLength), ValLengthLoc);
  return Error::success();
}

Error ResourceFileWriter::writeVersionInfoBody(const RCResource *Base) {
  auto *Res = cast<VersionInfoResource>(Base);

  const auto &FixedData = Res->FixedData;

  struct /* VS_FIXEDFILEINFO */ {
    ulittle32_t Signature = ulittle32_t(0xFEEF04BD);
    ulittle32_t StructVersion = ulittle32_t(0x10000);
    // It's weird to have most-significant DWORD first on the little-endian
    // machines, but let it be this way.
    ulittle32_t FileVersionMS;
    ulittle32_t FileVersionLS;
    ulittle32_t ProductVersionMS;
    ulittle32_t ProductVersionLS;
    ulittle32_t FileFlagsMask;
    ulittle32_t FileFlags;
    ulittle32_t FileOS;
    ulittle32_t FileType;
    ulittle32_t FileSubtype;
    // MS implementation seems to always set these fields to 0.
    ulittle32_t FileDateMS = ulittle32_t(0);
    ulittle32_t FileDateLS = ulittle32_t(0);
  } FixedInfo;

  // First, VS_VERSIONINFO.
  auto LengthLoc = writeInt<uint16_t>(0);
  writeInt<uint16_t>(sizeof(FixedInfo));
  writeInt<uint16_t>(0);
  cantFail(writeCString("VS_VERSION_INFO"));
  padStream(sizeof(uint32_t));

  using VersionInfoFixed = VersionInfoResource::VersionInfoFixed;
  auto GetField = [&](VersionInfoFixed::VersionInfoFixedType Type) {
    static const SmallVector<uint32_t, 4> DefaultOut{0, 0, 0, 0};
    if (!FixedData.IsTypePresent[(int)Type])
      return DefaultOut;
    return FixedData.FixedInfo[(int)Type];
  };

  auto FileVer = GetField(VersionInfoFixed::FtFileVersion);
  RETURN_IF_RANGE_ERROR(checkNumberFits<uint16_t>(*llvm::max_element(FileVer),
                                                  "FILEVERSION fields"));
  FixedInfo.FileVersionMS = (FileVer[0] << 16) | FileVer[1];
  FixedInfo.FileVersionLS = (FileVer[2] << 16) | FileVer[3];

  auto ProdVer = GetField(VersionInfoFixed::FtProductVersion);
  RETURN_IF_RANGE_ERROR(checkNumberFits<uint16_t>(*llvm::max_element(ProdVer),
                                                  "PRODUCTVERSION fields"));
  FixedInfo.ProductVersionMS = (ProdVer[0] << 16) | ProdVer[1];
  FixedInfo.ProductVersionLS = (ProdVer[2] << 16) | ProdVer[3];

  FixedInfo.FileFlagsMask = GetField(VersionInfoFixed::FtFileFlagsMask)[0];
  FixedInfo.FileFlags = GetField(VersionInfoFixed::FtFileFlags)[0];
  FixedInfo.FileOS = GetField(VersionInfoFixed::FtFileOS)[0];
  FixedInfo.FileType = GetField(VersionInfoFixed::FtFileType)[0];
  FixedInfo.FileSubtype = GetField(VersionInfoFixed::FtFileSubtype)[0];

  writeObject(FixedInfo);
  padStream(sizeof(uint32_t));

  RETURN_IF_ERROR(writeVersionInfoBlock(Res->MainBlock));

  // FIXME: check overflow?
  writeObjectAt(ulittle16_t(tell() - LengthLoc), LengthLoc);

  return Error::success();
}

Expected<std::unique_ptr<MemoryBuffer>>
ResourceFileWriter::loadFile(StringRef File) const {
  auto Result = findAndLoadFile(File);
  // openrt RC-MESSAGES: any failure is rc.exe's "file not found".
  if (!Result && Params.RcMode) {
    consumeError(Result.takeError());
    return make_error<RcMessageError>(2135, "file not found: " + Twine(File));
  }
  return Result;
}

Expected<std::unique_ptr<MemoryBuffer>>
ResourceFileWriter::findAndLoadFile(StringRef File) const {
  SmallString<128> Path;
  SmallString<128> Cwd;

  // 0. The file path is absolute or has a root directory, so we shouldn't
  // try to append it on top of other base directories. (An absolute path
  // must have a root directory, but e.g. the path "\dir\file" on windows
  // isn't considered absolute, but it does have a root directory. As long as
  // sys::path::append doesn't handle appending an absolute path or a path
  // starting with a root directory on top of a base, we must handle this
  // case separately at the top. C++17's path::append handles that case
  // properly though, so if using that to append paths below, this early
  // exception case could be removed.)
  if (sys::path::has_root_directory(File))
    return errorOrToExpected(MemoryBuffer::getFile(
        File, /*IsText=*/false, /*RequiresNullTerminator=*/false));

  // 1. The current working directory.
  sys::fs::current_path(Cwd);
  Path.assign(Cwd.begin(), Cwd.end());
  sys::path::append(Path, File);
  if (sys::fs::exists(Path))
    return errorOrToExpected(MemoryBuffer::getFile(
        Path, /*IsText=*/false, /*RequiresNullTerminator=*/false));

  // 2. The directory of the input resource file, if it is different from the
  // current working directory.
  StringRef InputFileDir = sys::path::parent_path(Params.InputFilePath);
  Path.assign(InputFileDir.begin(), InputFileDir.end());
  sys::path::append(Path, File);
  if (sys::fs::exists(Path))
    return errorOrToExpected(MemoryBuffer::getFile(
        Path, /*IsText=*/false, /*RequiresNullTerminator=*/false));

  // 3. All of the include directories specified on the command line.
  for (StringRef ForceInclude : Params.Include) {
    Path.assign(ForceInclude.begin(), ForceInclude.end());
    sys::path::append(Path, File);
    if (sys::fs::exists(Path))
      return errorOrToExpected(MemoryBuffer::getFile(
          Path, /*IsText=*/false, /*RequiresNullTerminator=*/false));
  }

  if (!Params.NoInclude) {
    if (auto Result = llvm::sys::Process::FindInEnvPath("INCLUDE", File))
      return errorOrToExpected(MemoryBuffer::getFile(
          *Result, /*IsText=*/false, /*RequiresNullTerminator=*/false));
  }

  return make_error<StringError>("error : file not found : " + Twine(File),
                                 inconvertibleErrorCode());
}

} // namespace rc
} // namespace llvm
