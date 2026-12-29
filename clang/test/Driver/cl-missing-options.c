// Documented cl.exe switches that clang-cl lacked are accepted as no-ops
// (tasks/compat/10). /PD warns D9007 without /Zc:preprocessor, as cl does; /PH
// has an effect with /E, /EP and /P only (Preprocessor/ms-dump-macros.c).
// /templateDepth:N maps to -ftemplate-depth=N.

// RUN: %clang_cl /c /Gu /PH /feature:APX /fpcvt:IA /fpcvt:BC /jumptablerdata \
// RUN:   /limitTemplateNotes:5 /presetPadding /volatileMetadata \
// RUN:   /volatileMetadata- /sourcelink%s /templateDepth:1000 -### \
// RUN:   -- %s 2>&1 | FileCheck %s --check-prefix=NOOP
// NOOP-NOT: {{warning(:| D9)}}
// NOOP-NOT: {{error(:| D8)}}
// NOOP-NOT: "-fms-dump-file-hashes"
// NOOP: "-ftemplate-depth=1000"

// RUN: %clang_cl /c /PD -### -- %s 2>&1 | FileCheck %s --check-prefix=PD
// PD: warning D9007 : '/PD' has no effect without '/Zc:preprocessor'
// PD-NOT: "-fms-dump-macros"

// RUN: %clang_cl /c /PD /Zc:preprocessor -### -- %s 2>&1 | FileCheck %s --check-prefix=PDZC
// PDZC-NOT: D9007
// PDZC-NOT: warning
// PDZC: "-fms-dump-macros"
// RUN: %clang_cl /EP /PH -### -- %s 2>&1 | FileCheck %s --check-prefix=PH
// PH: "-fms-dump-file-hashes"

// Undocumented cl.exe toggles are accepted silently.
// RUN: %clang_cl /c /Zf /WL- /typedil /presetPointers- /presetScalars \
// RUN:   /allowSuper -### -- %s 2>&1 | FileCheck %s --check-prefix=NOOP-HIDDEN
// NOOP-HIDDEN-NOT: {{warning(:| D9)}}
// NOOP-HIDDEN-NOT: {{error(:| D8)}}

// Other spellings are not cl switches: unknown /options stay D9002 (ignored).
// RUN: %clang_cl /c /feature:FOO -### -- %s 2>&1 | FileCheck %s --check-prefix=UNK
// UNK: warning D9002 : skipping unrecognized option '/feature:FOO'
