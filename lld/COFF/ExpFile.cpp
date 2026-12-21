//===- ExpFile.cpp --------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The export file (.exp) written beside the import library. The writer is
// shared with llvm-lib (llvm/Object/COFFExportFile.h, layout described in
// llvm/lib/Object/COFFExportFile.cpp); this file maps lld's exports onto it.
//
//===----------------------------------------------------------------------===//

#include "COFFLinkerContext.h"
#include "Config.h"
#include "Driver.h"
#include "SymbolTable.h"
#include "lld/Common/ErrorHandler.h"
#include "llvm/Object/COFFExportFile.h"

using namespace llvm;
using namespace llvm::object;

namespace lld::coff {

static std::vector<COFFExpExport> toExpExports(ArrayRef<Export> exports) {
  std::vector<COFFExpExport> v;
  v.reserve(exports.size());
  for (const Export &e : exports) {
    COFFExpExport x;
    x.ExportName = e.exportName.str();
    if (!e.exportAs.empty() && e.layoutName != e.exportName)
      x.LayoutName = e.layoutName.str();
    x.SymbolName = (e.symbolName.empty() ? e.name : e.symbolName).str();
    x.ForwardTo = e.forwardTo.str();
    x.ForwarderSymbol = e.name.str();
    x.Ordinal = e.ordinal;
    x.ExplicitOrdinal = e.explicitOrdinal;
    x.Noname = e.noname;
    x.Data = e.data;
    x.Constant = e.constant;
    x.Private = e.isPrivate;
    v.push_back(std::move(x));
  }
  return v;
}

void writeExportFile(COFFLinkerContext &ctx, SymbolTable &symtab,
                     StringRef path, StringRef dllName) {
  MachineTypes machine = ctx.config.machine;
  std::vector<COFFExpExport> exports = toExpExports(symtab.exports);
  std::vector<COFFExpExport> native;
  if (machine == ARM64X && ctx.hybridSymtab)
    native = toExpExports(ctx.hybridSymtab->exports);
  COFFExpFileInfo info;
  info.Argv0 = ctx.config.argv.empty() ? "lld-link" : ctx.config.argv[0].str();
  info.DefFile = ctx.config.defFile;
  info.Directives = ctx.config.defDirectives;
  if (Error err =
          writeCOFFExportFile(path, dllName, exports, native, machine, info))
    Err(ctx) << toString(std::move(err));
}

} // namespace lld::coff
