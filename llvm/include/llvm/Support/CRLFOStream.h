//===- CRLFOStream.h - Text output with CRLF line ends ----------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// link.exe and lib.exe end every line they write to stdout with CRLF, to a
// console, a pipe and a file alike. llvm::outs() is a binary stream, so
// lld-link and llvm-lib write their text through this adapter (F234; it
// replaces the loops F228 and B18 used for the logo and /?).
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_SUPPORT_CRLFOSTREAM_H
#define LLVM_SUPPORT_CRLFOSTREAM_H

#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Support/raw_ostream.h"

namespace llvm {

/// Forwards text to another stream and writes "\n" as "\r\n". A "\n" that
/// already follows a "\r" is left alone, so adapters nest and no line ends in
/// "\r\r\n". On Windows llvm::errs() is a text-mode descriptor whose CRT adds
/// the "\r" itself; the adapter passes text to it unchanged.
///
/// The adapter has no buffer of its own and flushes the other stream after
/// each complete line: nothing is lost when the process ends without
/// destroying the adapter.
class CRLFOStream final : public raw_ostream {
  raw_ostream &OS;
  bool Translate = true;
  char Last = 0;

  void write_impl(const char *Ptr, size_t Size) override {
    StringRef S(Ptr, Size);
    if (Translate) {
      SmallString<256> Buf;
      for (char C : S) {
        if (C == '\n' && Last != '\r')
          Buf.push_back('\r');
        Buf.push_back(C);
        Last = C;
      }
      OS << Buf;
    } else {
      OS << S;
    }
    if (S.ends_with("\n"))
      OS.flush();
  }

  uint64_t current_pos() const override { return OS.tell(); }

public:
  explicit CRLFOStream(raw_ostream &OS)
      : raw_ostream(/*unbuffered=*/true), OS(OS) {
#ifdef _WIN32
    Translate = &OS != &errs();
#endif
    enable_colors(OS.colors_enabled());
  }

  bool is_displayed() const override { return OS.is_displayed(); }
  bool has_colors() const override { return OS.has_colors(); }
};

} // namespace llvm

#endif // LLVM_SUPPORT_CRLFOSTREAM_H
