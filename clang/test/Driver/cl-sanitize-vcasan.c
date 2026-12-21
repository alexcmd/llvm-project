// F218: cl /fsanitize=address objects name, after /InferAsanLibs, cl's ASan
// report hook library of the object's C runtime and force its marker symbol
// (observed, cl 19.51: /InferAsanLibs /INCLUDE:__you_must_link_with_VCAsan_lib
// /DEFAULTLIB:"VCASAN"; VCASAND, LIBVCASAN, LIBVCASAND for /MDd, /MT, /MTd;
// the same under /Zl; x86 /INCLUDE:___you_must_link_with_VCAsan_lib; neither
// under /fno-sanitize-address-vcasan-lib). Ours do the same with the openrt
// library names (OpenRTLibNames.h); an openrt layout's libmap may map them.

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
// MD: "--linker-option=/INFERASANLIBS" "--linker-option=/include:__you_must_link_with_VCAsan_lib" "--dependent-lib=openasan_report_md"
// MDD: "--linker-option=/INFERASANLIBS" "--linker-option=/include:__you_must_link_with_VCAsan_lib" "--dependent-lib=openasan_report_mdd"
// MT: "--linker-option=/INFERASANLIBS" "--linker-option=/include:__you_must_link_with_VCAsan_lib" "--dependent-lib=openasan_report_mt"
// MTD: "--linker-option=/INFERASANLIBS" "--linker-option=/include:__you_must_link_with_VCAsan_lib" "--dependent-lib=openasan_report_mtd"

// RUN: %clang_cl --target=i686-pc-windows-msvc /fsanitize=address /MDd /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefixes=X86 %s
// X86: "--linker-option=/INFERASANLIBS" "--linker-option=/include:___you_must_link_with_VCAsan_lib" "--dependent-lib=openasan_report_mdd"

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=address /fno-sanitize-address-vcasan-lib /MD /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=NOVC %s
// NOVC-NOT: argument unused
// NOVC: "--linker-option=/INFERASANLIBS"
// NOVC-NOT: VCAsan
// NOVC-NOT: openasan_report

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=address -fno-rtlib-defaultlib /MD /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=NODEF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=fuzzer /MD /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=NODEF %s
// NODEF-NOT: VCAsan
// NODEF-NOT: openasan_report

// The libmap of an openrt layout around the driver maps the name, as for the
// C runtime (cl-openrt-libnames.c).
// RUN: rm -rf %t && mkdir -p %t/dev/bin %t/dev/lib
// RUN: echo '{"toolchain": false, "libmap": "lib/openrt-libmap.txt"}' > %t/dev/manifest.json
// RUN: printf 'openasan_report_mtd\tlibvcasand\n' > %t/dev/lib/openrt-libmap.txt
// RUN: env -u INCLUDE -u EXTERNAL_INCLUDE -u LIB -u VCToolsInstallDir -u VCINSTALLDIR \
// RUN:   %clang_cl -ccc-install-dir %t/dev/bin --target=x86_64-pc-windows-msvc \
// RUN:   /fsanitize=address /MTd -### -c -- %s 2>&1 | FileCheck --check-prefix=MAP %s
// MAP: "--linker-option=/include:__you_must_link_with_VCAsan_lib" "--dependent-lib=libvcasand"

// The fork source spells no vendor library name for the hook.
// RUN: not grep -E '^[[:space:]]*[^[:space:]/].*"(LIB)?VCASAND?"' %S/../../lib/Driver/SanitizerArgs.cpp
