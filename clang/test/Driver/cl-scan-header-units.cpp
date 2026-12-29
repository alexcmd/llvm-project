// CL-SCAN-DEPENDENCIES: header units in a cl /scanDependencies scan, as measured
// with cl 19.51. An imported header is read in the same scan: what it imports is
// listed (the named modules first), it sees the predefined macros and those of
// the command line only, and the macros it defines are visible after the import.
// With /translateInclude an #include that cl translates is such an import.

// RUN: rm -rf %t && split-file %s %t && cd %t
// DEFINE: %{scan} = %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /std:c++20 /scanDependencies-
// DEFINE: %{requires} = %python %S/Inputs/cl-scan-requires.py

// The imports of the header, once for two imports; its macro is visible.
// RUN: %{scan} -- nested.cpp 2>nested.cpp.err | %{requires} \
// RUN:   | FileCheck --match-full-lines --check-prefix=NESTED %s
// NESTED: requires: in1 a "x1.h"=*\x1.h

// #pragma once is shared with the source, in both orders.
// RUN: %{scan} -- once1.cpp 2>once1.cpp.err | %{requires} \
// RUN:   | FileCheck --match-full-lines --check-prefix=ONCE1 %s
// ONCE1: requires: in1 "once.h"=*\once.h
// RUN: %{scan} -- once2.cpp 2>once2.cpp.err | %{requires} \
// RUN:   | FileCheck --match-full-lines --check-prefix=ONCE2 %s
// ONCE2: requires: in1 "once.h"=*\once.h

// The macro of the header replaces the one that is there; the last import wins.
// RUN: %{scan} -- over.cpp 2>over.cpp.err | %{requires} \
// RUN:   | FileCheck --match-full-lines --check-prefix=OVER %s
// OVER: requires: two three "a2.h"=*\a2.h "a3.h"=*\a3.h

// Another import brings the macros back, also through another header unit.
// RUN: %{scan} -- again.cpp 2>again.cpp.err | %{requires} \
// RUN:   | FileCheck --match-full-lines --check-prefix=AGAIN %s
// AGAIN: requires: back1 back2 "def.h"=*\def.h "viadef.h"=*\viadef.h

// The header sees /D, not the macros of the source or of /FI, and its #undef
// does not reach the source.
// RUN: %{scan} /DCMD /FIfi.h -- isolated.cpp 2>isolated.cpp.err | %{requires} \
// RUN:   | FileCheck --match-full-lines --check-prefix=ISOLATED %s
// ISOLATED: requires: cmd cmdleft "iso.h"=*\iso.h

// A header unit inside an included header, and /showIncludes: every header once,
// where it was entered first.
// RUN: %{scan} /showIncludes -- deep.cpp 2>deep.cpp.err | %{requires} \
// RUN:   | FileCheck --match-full-lines --check-prefix=DEEP %s
// DEEP: requires: dd zz fromin "d1.h"=*\d1.h "z.h"=*\z.h
// RUN: FileCheck --check-prefix=SHOW --implicit-check-not=including %s < deep.cpp.err
// SHOW: including file: {{[^ ].*}}d1.h
// SHOW: including file:  {{[^ ].*}}in.h
// SHOW: including file:   {{[^ ].*}}z.h
// SHOW: including file:    {{[^ ].*}}deep.h

// /sourceDependencies lists the imported header among the includes.
// RUN: %{scan} /sourceDependencies sd.json -- over.cpp 2>&1 | FileCheck --check-prefix=SD-SCAN %s
// RUN: FileCheck --check-prefix=SD %s < sd.json
// SD-SCAN: "sd.json"
// SD:      "Includes": [
// SD-NEXT:   "{{.*}}a2.h",
// SD-NEXT:   "{{.*}}a3.h"
// SD-NEXT: ],
// SD:      "ImportedHeaderUnits": []

// Headers that import each other, and a missing header, fail the scan.
// RUN: not %{scan} -- cycle.cpp 2>&1 | FileCheck --check-prefix=CYCLE %s
// CYCLE: error: #include nested too deeply
// RUN: not %{scan} -- missing.cpp 2>&1 | FileCheck --check-prefix=MISSING %s
// MISSING: fatal error: 'nope.h' file not found

// /translateInclude: header-units.json (with comments) beside the header lists
// it, in any case; "logical-name" is the name in the #include.
// RUN: %{scan} /translateInclude -- trans.cpp 2>trans.cpp.err | %{requires} \
// RUN:   | FileCheck --match-full-lines --check-prefix=TRANS %s
// TRANS: requires: s plain "hu/s.h"=*\s.h "hu/../hu/s.h"=*\s.h
// RUN: %{scan} -- trans.cpp 2>trans.cpp.err | %{requires} \
// RUN:   | FileCheck --match-full-lines --check-prefix=NOTRANS %s
// NOTRANS: requires: s s plain

// It is isolated as an import is, in a global module fragment too.
// RUN: %{scan} /translateInclude -- gmf.cpp 2>gmf.cpp.err | %{requires} \
// RUN:   | FileCheck --match-full-lines --check-prefix=GMF %s
// GMF: requires: "hu/o.h"=*\o.h

// A file of another version, or one that does not parse, is ignored.
// RUN: %{scan} /translateInclude -- otherver.cpp 2>otherver.cpp.err | %{requires} \
// RUN:   | FileCheck --match-full-lines --check-prefix=OTHERVER %s
// OTHERVER: requires: v w

// /headerUnit:quote and /headerUnit:angle name a header for either form, and the
// name is then its source-path; /headerUnit names the file. No .ifc has to exist.
// RUN: %{scan} /I. /translateInclude /headerUnit:angle v.h=v.ifc /headerUnit:quote other.h=o.ifc -- named1.cpp 2>named1.cpp.err | %{requires} \
// RUN:   | FileCheck --match-full-lines --check-prefix=NAMED %s
// NAMED: requires: v "v.h"=v.h
// RUN: %{scan} /I. /headerUnit:quote v.h=v.ifc -- namedimp.cpp 2>namedimp.cpp.err | %{requires} \
// RUN:   | FileCheck --match-full-lines --check-prefix=NAMEDIMP %s
// NAMEDIMP: requires: v "v.h"=v.h
// RUN: %{scan} /I. /translateInclude /headerUnit v.h=v.ifc -- named.cpp 2>named.cpp.err | %{requires} \
// RUN:   | FileCheck --match-full-lines --check-prefix=FILE %s
// FILE: requires: v "v.h"=*\v.h <v.h>=*\v.h

// /sourceDependencies:directives lists what the source itself says.
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /nologo /std:c++20 /sourceDependencies:directives dir.json -- nested.cpp
// RUN: FileCheck --check-prefix=DIRECTIVES %s < dir.json
// DIRECTIVES:     "ImportedModules": [
// DIRECTIVES-NOT: in1
// DIRECTIVES:     "ImportedHeaderUnits": [

//--- nested.cpp
import "x1.h";
import "x1.h";
#if X
import a;
#endif
//--- x1.h
#define X 1
import in1;
//--- once1.cpp
#include "once.h"
import "once.h";
//--- once2.cpp
import "once.h";
#include "once.h"
//--- once.h
#pragma once
import in1;
//--- over.cpp
#define A 1
import "a2.h";
#if A == 2
import two;
#endif
import "a3.h";
#if A == 3
import three;
#endif
//--- a2.h
#define A 2
//--- a3.h
#define A 3
//--- again.cpp
import "def.h";
#undef X
import "def.h";
#ifdef X
import back1;
#endif
#undef X
import "viadef.h";
#ifdef X
import back2;
#endif
//--- def.h
#define X
//--- viadef.h
import "def.h";
//--- isolated.cpp
#define SRC
import "iso.h";
#ifdef CMD
import cmdleft;
#endif
//--- fi.h
#define FI
//--- iso.h
#ifdef CMD
import cmd;
#endif
#ifdef SRC
import src;
#endif
#ifdef FI
import fi;
#endif
#undef CMD
//--- deep.cpp
import "d1.h";
//--- d1.h
#include "in.h"
import "z.h";
//--- in.h
import "z.h";
import fromin;
//--- z.h
#include "deep.h"
import zz;
//--- deep.h
import dd;
//--- cycle.cpp
import "c1.h";
//--- c1.h
import "c2.h";
//--- c2.h
import "c1.h";
//--- missing.cpp
import "nope.h";
//--- trans.cpp
#include "hu/s.h"
#include "hu/../hu/s.h"
#include "hu/plain.h"
//--- hu/s.h
import s;
//--- hu/plain.h
import plain;
//--- hu/o.h
#ifdef O
import o;
#endif
//--- hu/header-units.json
// first line
{
  "Version": "1.0", /* "Version": "2.0" */
  "BuildAsHeaderUnits": [
    // "plain.h",
    "S.h",
    "o.h"
  ]
}
//--- gmf.cpp
module;
#define O
#include "hu/o.h"
export module m;
//--- otherver.cpp
#include "v2/v.h"
#include "bad/w.h"
//--- v2/v.h
import v;
//--- v2/header-units.json
{"Version": "2.0", "BuildAsHeaderUnits": ["v.h"]}
//--- bad/w.h
import w;
//--- bad/header-units.json
{"Version": "1.0",, "BuildAsHeaderUnits": ["w.h"]}
//--- named.cpp
#include "v.h"
#include <v.h>
//--- named1.cpp
#include "v.h"
//--- namedimp.cpp
import "v.h";
//--- v.h
import v;
