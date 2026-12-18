// SANITIZER-CL: what clang-cl records for /fsanitize=address, /fsanitize=fuzzer
// and /fsanitize-coverage=, as cl does (observed with cl 19.51 and link.exe
// /VERBOSE): a separate link finds the runtime libraries by itself.

// ASan: the object asks the linker to infer the runtime (cl: /InferAsanLibs);
// no stack use-after-return instrumentation unless asked for.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=address /MD /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=ASAN %s
// ASAN-NOT: not allowed with
// ASAN: "--linker-option=/INFERASANLIBS"
// ASAN: "-fsanitize=address"
// ASAN: "-fsanitize-address-use-after-return=never"

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=address /fsanitize-address-use-after-return \
// RUN:   /fno-sanitize-address-vcasan-lib /MT /c -### -- %s 2>&1 | FileCheck --check-prefix=UAR %s
// UAR-NOT: argument unused
// UAR-NOT: error:
// UAR: "-fsanitize-address-use-after-return=runtime"

// The debug C runtimes are accepted, as by cl.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=address /MTd /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=ASAN %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=address /MDd /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=ASAN %s

// /Zl-like opt-out of runtime default libs drops the request.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=address -fno-rtlib-defaultlib /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=NODEF %s
// NODEF-NOT: INFERASANLIBS

// libFuzzer: the library of the object's C runtime and its main; coverage as cl's
// (inline 8-bit counters, trace-cmp, trace-div).
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=fuzzer /MT /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefixes=FUZZ,FUZZ-MT %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=fuzzer /MTd /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefixes=FUZZ,FUZZ-MTD %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=fuzzer /MD /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefixes=FUZZ,FUZZ-MD %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=fuzzer /MDd /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefixes=FUZZ,FUZZ-MDD %s
// FUZZ-NOT: unknown argument
// FUZZ: "-fsanitize-coverage-trace-cmp"
// FUZZ: "-fsanitize-coverage-trace-div"
// FUZZ: "-fsanitize-coverage-inline-8bit-counters"
// FUZZ-MT: "--dependent-lib=clang_rt.fuzzer_MT-x86_64.lib"
// FUZZ-MTD: "--dependent-lib=clang_rt.fuzzer_MTd-x86_64.lib"
// FUZZ-MD: "--dependent-lib=clang_rt.fuzzer_MD-x86_64.lib"
// FUZZ-MDD: "--dependent-lib=clang_rt.fuzzer_MDd-x86_64.lib"
// FUZZ: "--linker-option=/include:main"

// /fsanitize=address /fsanitize=fuzzer (cl takes one value per option).
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=address /fsanitize=fuzzer /MD /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=BOTH %s
// BOTH: "--linker-option=/INFERASANLIBS"
// BOTH: "--dependent-lib=clang_rt.fuzzer_MD-x86_64.lib"
// BOTH: "-fsanitize=address,fuzzer{{.*}}"

// /fsanitize-coverage= with '/', one kind per option; a kind without a counter
// (edge, trace-cmp alone) instruments nothing, as with cl.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize-coverage=inline-8bit-counters \
// RUN:   /fsanitize-coverage=trace-cmp /c -### -- %s 2>&1 | FileCheck --check-prefix=COV %s
// COV-NOT: unknown argument
// COV: "-fsanitize-coverage-type=3"
// COV: "-fsanitize-coverage-trace-cmp"
// COV: "-fsanitize-coverage-inline-8bit-counters"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize-coverage=inline-bool-flag \
// RUN:   /fsanitize-coverage=trace-div /c -### -- %s 2>&1 | FileCheck --check-prefix=COV-BOOL %s
// COV-BOOL: "-fsanitize-coverage-trace-div"
// COV-BOOL: "-fsanitize-coverage-inline-bool-flag"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize-coverage=edge /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=COV-NONE %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize-coverage=trace-cmp /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=COV-NONE %s
// COV-NONE-NOT: unknown argument
// COV-NONE-NOT: -fsanitize-coverage
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=fuzzer /fno-sanitize-coverage=trace-cmp /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=COV-NO-CMP %s
// COV-NO-CMP-NOT: -fsanitize-coverage-trace-cmp

// The driver's own link passes the libraries and tells lld-link not to infer them.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=fuzzer /MD -fuse-ld=lld -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=LINK-FUZZ %s
// LINK-FUZZ: lld-link
// LINK-FUZZ: "-wholearchive:{{.*}}clang_rt.fuzzer_MD-x86_64.lib"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=address /MD -fuse-ld=lld -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=LINK-ASAN %s
// LINK-ASAN: lld-link
// LINK-ASAN: "{{.*}}clang_rt.asan_dynamic-x86_64.lib"
// LINK-ASAN: "-wholearchive:{{.*}}clang_rt.asan_dynamic_runtime_thunk-x86_64.lib"
// LINK-ASAN: "/INFERASANLIBS:NO"
