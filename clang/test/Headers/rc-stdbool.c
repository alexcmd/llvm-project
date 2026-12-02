// openrt RC-RESOURCE-DIR: llvm-rc reads stdbool.h from the resource directory
// of an openrt root; rc reads its directives (no __has_include_next), and they
// give no message there.
// RUN: rm -rf %t && mkdir -p %t
// RUN: echo '#include <stdbool.h>' > %t/a.rc
// RUN: echo '1 RCDATA { __bool_true_false_are_defined, true }' >> %t/a.rc
// RUN: llvm-rc /x /i %resource_dir /fo %t/o.res %t/a.rc 2>&1 | FileCheck %s --allow-empty --implicit-check-not=warning --implicit-check-not=error
// RUN: llvm-readobj --coff-resources %t/o.res | FileCheck %s --check-prefix=RES
// RES: Data size: 4
// And with clang, as before.
// RUN: %clang_cc1 -E %s | FileCheck %s --check-prefix=C
// C: ok 1 1
#include <stdbool.h>
ok __bool_true_false_are_defined true
