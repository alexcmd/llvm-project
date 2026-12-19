// F215: cl /fsanitize=fuzzer names, after libFuzzer, the sancov library of the
// object's C runtime (observed, cl 19.51: /DEFAULTLIB:"clang_rt.fuzzer_MD-
// x86_64.lib" /DEFAULTLIB:"sancov.lib" /INCLUDE:main; sancovd, libsancov,
// libsancovd for /MDd, /MT, /MTd; the same under /Zl and with
// /fsanitize=address; nothing for /fsanitize=fuzzer-no-link).

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=fuzzer /MD /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefixes=MD %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=fuzzer /MDd /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefixes=MDD %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=fuzzer /MT /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefixes=MT %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=fuzzer /MTd /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefixes=MTD %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=fuzzer /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefixes=MT %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=fuzzer /MD /Zl /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefixes=MD %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=fuzzer /fsanitize=address /MTd /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefixes=MTD %s
// MD: "--dependent-lib=clang_rt.fuzzer_MD-x86_64.lib" "--dependent-lib=sancov.lib" "--linker-option=/include:main"
// MDD: "--dependent-lib=clang_rt.fuzzer_MDd-x86_64.lib" "--dependent-lib=sancovd.lib" "--linker-option=/include:main"
// MT: "--dependent-lib=clang_rt.fuzzer_MT-x86_64.lib" "--dependent-lib=libsancov.lib" "--linker-option=/include:main"
// MTD: "--dependent-lib=clang_rt.fuzzer_MTd-x86_64.lib" "--dependent-lib=libsancovd.lib" "--linker-option=/include:main"

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=fuzzer-no-link /MD /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=NOLINK %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=fuzzer -fno-rtlib-defaultlib /MD /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=NOLINK %s
// NOLINK-NOT: sancov{{d?}}.lib
