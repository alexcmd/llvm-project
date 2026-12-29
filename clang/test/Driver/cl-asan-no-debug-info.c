// CL-ASAN-NO-DEBUG-INFO: cl 14.51 (observed) warns C5072, level 1, once per
// translation unit it generates code for with /fsanitize=address and neither
// /Zi nor /Z7: silent at /W0, /w and /wd5072, an error with /WX and /we5072,
// silent with /Zs and /P; /fsanitize=fuzzer alone does not warn.

// The level: on from /W1 (the default), off at /W0; /wd5072 wins.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=address /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=FLAG-ON %s
// FLAG-ON: "-Wmicrosoft-asan-no-debug-info"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=address /W0 /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=FLAG-OFF %s
// FLAG-OFF: "-cc1"
// FLAG-OFF-NOT: "-Wmicrosoft-asan-no-debug-info"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=address /wd5072 /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=FLAG-WD %s
// FLAG-WD: "-Wno-microsoft-asan-no-debug-info"

// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /fsanitize=address /c /clang:-emit-llvm /Fo%t.bc -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=WARN %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /fsanitize=address /fsanitize=fuzzer /c /clang:-emit-llvm /Fo%t.bc -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=WARN %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /fsanitize=address /O2 /c /clang:-emit-llvm /Fo%t.bc -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=WARN %s
// WARN: warning: ASAN enabled without debug information emission. Enable debug info for better ASAN error reporting
// WARN-NOT: ASAN enabled

// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /fsanitize=address /Zi /c /clang:-emit-llvm /Fo%t.bc -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=NONE --allow-empty %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /fsanitize=address /Z7 /c /clang:-emit-llvm /Fo%t.bc -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=NONE --allow-empty %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /fsanitize=address /W0 /c /clang:-emit-llvm /Fo%t.bc -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=NONE --allow-empty %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /fsanitize=address /w /c /clang:-emit-llvm /Fo%t.bc -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=NONE --allow-empty %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /fsanitize=address /wd5072 /c /clang:-emit-llvm /Fo%t.bc -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=NONE --allow-empty %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /fsanitize=fuzzer /c /clang:-emit-llvm /Fo%t.bc -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=NONE --allow-empty %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /fsanitize=address /Zs -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=NONE --allow-empty %s
// RUN: %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /fsanitize=address /E -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=NONE --allow-empty %s
// NONE-NOT: ASAN enabled

// RUN: not %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /fsanitize=address /WX /c /clang:-emit-llvm /Fo%t.bc -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=ERR-WX %s
// RUN: not %clang_cl -fno-ms-cl-diagnostics --target=x86_64-pc-windows-msvc /fsanitize=address /we5072 /c /clang:-emit-llvm /Fo%t.bc -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=ERR %s
// ERR-WX: error: the following warning is treated as an error
// ERR-WX: warning: ASAN enabled without debug information emission
// ERR: error: ASAN enabled without debug information emission

int main(void) { return 0; }
