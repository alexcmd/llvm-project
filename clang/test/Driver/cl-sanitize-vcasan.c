// F218: cl /fsanitize=address objects name, after /InferAsanLibs, cl's vcasan
// library of the object's C runtime and force its marker symbol (observed,
// cl 19.51: /InferAsanLibs /INCLUDE:__you_must_link_with_VCAsan_lib
// /DEFAULTLIB:"VCASAN"; VCASAND, LIBVCASAN, LIBVCASAND for /MDd, /MT, /MTd;
// the same under /Zl; x86 /INCLUDE:___you_must_link_with_VCAsan_lib; neither
// under /fno-sanitize-address-vcasan-lib). link.exe pulls vcasan.obj only
// through them, and /NODEFAULTLIB:vcasan.lib fails LNK2001 for cl's objects.

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=address /MD /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefixes=MD %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=address /MDd /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefixes=MDD %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=address /MT /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefixes=MT %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=address /MTd /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefixes=MTD %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=address /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefixes=MT %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=address /MD /Zl /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefixes=MD %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=address /fsanitize=fuzzer /MTd /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefixes=MTD %s
// MD: "--linker-option=/INFERASANLIBS" "--linker-option=/include:__you_must_link_with_VCAsan_lib" "--dependent-lib=VCASAN"
// MDD: "--linker-option=/INFERASANLIBS" "--linker-option=/include:__you_must_link_with_VCAsan_lib" "--dependent-lib=VCASAND"
// MT: "--linker-option=/INFERASANLIBS" "--linker-option=/include:__you_must_link_with_VCAsan_lib" "--dependent-lib=LIBVCASAN"
// MTD: "--linker-option=/INFERASANLIBS" "--linker-option=/include:__you_must_link_with_VCAsan_lib" "--dependent-lib=LIBVCASAND"

// RUN: %clang_cl --target=i686-pc-windows-msvc /fsanitize=address /MDd /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefixes=X86 %s
// X86: "--linker-option=/INFERASANLIBS" "--linker-option=/include:___you_must_link_with_VCAsan_lib" "--dependent-lib=VCASAND"

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=address /fno-sanitize-address-vcasan-lib /MD /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=NOVC %s
// NOVC-NOT: argument unused
// NOVC: "--linker-option=/INFERASANLIBS"
// NOVC-NOT: VCAsan
// NOVC-NOT: VCASAN

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=address -fno-rtlib-defaultlib /MD /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=NODEF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=fuzzer /MD /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=NODEF %s
// NODEF-NOT: VCAsan
// NODEF-NOT: VCASAN
