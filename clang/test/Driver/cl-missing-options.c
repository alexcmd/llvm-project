// Documented cl.exe switches that clang-cl lacked are accepted (cl 14.51:
// /Gu, /jumptablerdata and /limitTemplateNotes: change nothing in the program). /PD warns D9007 without /Zc:preprocessor, as cl does.
// /templateDepth:N maps to -ftemplate-depth=N.

// RUN: %clang_cl /c /Gu /PH /fpcvt:BC /jumptablerdata \
// RUN:   /limitTemplateNotes:5 /presetPadding \
// RUN:   /volatileMetadata- /sourcelink%s /templateDepth:1000 -### \
// RUN:   -- %s 2>&1 | FileCheck %s --check-prefix=NOOP
// NOOP-NOT: {{warning(:| D9)}}
// NOOP-NOT: {{error(:| D8)}}
// NOOP: "-ftemplate-depth=1000"

// RUN: %clang_cl /c /PD -### -- %s 2>&1 | FileCheck %s --check-prefix=PD
// PD: warning D9007 : '/PD' has no effect without '/Zc:preprocessor'

// RUN: %clang_cl /c /PD /Zc:preprocessor -### -- %s 2>&1 | FileCheck %s --check-prefix=PDZC
// PDZC-NOT: D9007
// PDZC-NOT: warning

// Undocumented cl.exe toggles are accepted silently.
// RUN: %clang_cl /c /Zf /WL- /typedil /typedil- /presetPointers- /presetScalars \
// RUN:   /allowSuper -### -- %s 2>&1 | FileCheck %s --check-prefix=NOOP-HIDDEN
// NOOP-HIDDEN-NOT: {{warning(:| D9)}}
// NOOP-HIDDEN-NOT: {{error(:| D8)}}

// An accepted option without its effect says so (cl-option-no-effect).
// RUN: %clang_cl /c /feature:APX /volatileMetadata -### -- %s 2>&1 | FileCheck %s --check-prefix=NOEFFECT
// NOEFFECT: warning: '/feature:APX' has no effect here: the code does not use the APX instructions
// NOEFFECT: warning: '/volatileMetadata' has no effect here

// CL-FP-TO-INT: /fpcvt.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /fpcvt:IA -### -- %s 2>&1 | FileCheck %s --check-prefix=IA
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /fpcvt:BC -### -- %s 2>&1 | FileCheck %s --check-prefix=BC
// RUN: not %clang_cl /c /fpcvt:IA /fpcvt:BC -### -- %s 2>&1 | FileCheck %s --check-prefix=IABC
// IA: "-fms-fpcvt-ia"
// BC-NOT: "-fms-fpcvt-ia"
// IABC: D8016 : '/fpcvt:IA' and '/fpcvt:BC' command-line options are incompatible

// CL-PRESET: the kinds add up, the last of an option and its '-' form counts.
// RUN: %clang_cl /c /presetPadding /presetPointers -### -- %s 2>&1 | FileCheck %s --check-prefix=PRESET
// RUN: %clang_cl /c /presetScalars /presetScalars- -### -- %s 2>&1 | FileCheck %s --check-prefix=PRESETOFF
// PRESET: "-fms-preset=13"
// PRESETOFF: warning D9025 : overriding '/presetScalars' with '/presetScalars-'
// PRESETOFF-NOT: "-fms-preset

// /forceZ7 is /Z7; /allowSuper- and /allowIfExists- forbid the keywords.
// RUN: %clang_cl /c /forceZ7 /allowSuper- /allowIfExists- -### -- %s 2>&1 | FileCheck %s --check-prefix=HIDDEN-ON
// HIDDEN-ON-DAG: "-debug-info-kind=
// HIDDEN-ON-DAG: "-fms-no-super"
// HIDDEN-ON-DAG: "-fms-no-if-exists"

// Other spellings are not cl switches: unknown /options stay D9002 (ignored).
// RUN: %clang_cl /c /feature:FOO -### -- %s 2>&1 | FileCheck %s --check-prefix=UNK
// UNK: warning D9002 : skipping unrecognized option '/feature:FOO'
