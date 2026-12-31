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
// (inline 8-bit counters, trace-cmp, trace-div; no PC table, no indirect calls).
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=fuzzer /MT /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefixes=FUZZ,FUZZ-MT %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=fuzzer /MTd /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefixes=FUZZ,FUZZ-MTD %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=fuzzer /MD /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefixes=FUZZ,FUZZ-MD %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=fuzzer /MDd /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefixes=FUZZ,FUZZ-MDD %s
// FUZZ-NOT: unknown argument
// FUZZ-NOT: -fsanitize-coverage-indirect-calls
// FUZZ: "-fsanitize-coverage-trace-cmp"
// FUZZ: "-fsanitize-coverage-trace-div"
// FUZZ: "-fsanitize-coverage-inline-8bit-counters"
// FUZZ-NOT: -fsanitize-coverage-pc-table
// FUZZ-NOT: ubsan_standalone
// FUZZ-MT: "--dependent-lib=clang_rt.fuzzer_MT-x86_64.lib"
// FUZZ-MTD: "--dependent-lib=clang_rt.fuzzer_MTd-x86_64.lib"
// FUZZ-MD: "--dependent-lib=clang_rt.fuzzer_MD-x86_64.lib"
// FUZZ-MDD: "--dependent-lib=clang_rt.fuzzer_MDd-x86_64.lib"
// FUZZ: "--linker-option=/include:main"

// -fsanitize=fuzzer-no-link (CW4): cl has no behaviour for it (D9002) and no libFuzzer is linked.
// The object names the UBSan standalone runtime, which defines the coverage callbacks, as the vendor clang-cl does.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -fsanitize=fuzzer-no-link /MD /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefixes=NOLINK,NOLINK-C %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -fsanitize=fuzzer-no-link /MTd /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefixes=NOLINK,NOLINK-C %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -fsanitize=fuzzer-no-link /TP /MD /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefixes=NOLINK,NOLINK-CXX %s
// NOLINK: "-fsanitize-coverage-inline-8bit-counters"
// NOLINK-NOT: clang_rt.fuzzer
// NOLINK-NOT: sancov{{d?}}.lib
// The name is the file of the resource directory, in either layout.
// NOLINK-C: "--dependent-lib=clang_rt.ubsan_standalone{{(-x86_64)?}}.lib"
// NOLINK-CXX: "--dependent-lib=clang_rt.ubsan_standalone{{(-x86_64)?}}.lib"
// NOLINK-CXX: "--dependent-lib=clang_rt.ubsan_standalone_cxx{{(-x86_64)?}}.lib"
// NOLINK: "-fsanitize=fuzzer-no-link"
// NOLINK-NOT: clang_rt.fuzzer
// NOLINK-NOT: sancov{{d?}}.lib
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -fsanitize=fuzzer-no-link /MD -fno-rtlib-defaultlib /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=NOLINK-NODEF %s
// NOLINK-NODEF: "-fsanitize-coverage-inline-8bit-counters"
// NOLINK-NODEF-NOT: dependent-lib
// NOLINK-NODEF: "-fsanitize=fuzzer-no-link"
// NOLINK-NODEF-NOT: dependent-lib
// /Zl drops the C runtime alone: the UBSan runtime is still named (vendor clang-cl 22.1.3, -###).
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -fsanitize=fuzzer-no-link /MD /Zl /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefixes=NOLINK-ZL %s
// NOLINK-ZL: "-D_VC_NODEFAULTLIB"
// NOLINK-ZL-NOT: "--dependent-lib=
// NOLINK-ZL: "--dependent-lib=clang_rt.ubsan_standalone{{(-x86_64)?}}.lib"
// NOLINK-ZL: "-fsanitize=fuzzer-no-link"
// NOLINK-ZL-NOT: "--dependent-lib=
// The ASan runtime and libFuzzer define the callbacks: they are named instead and no UBSan runtime.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -fsanitize=fuzzer-no-link /fsanitize=address /MD /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=NOLINK-ASAN %s
// NOLINK-ASAN: "--linker-option=/INFERASANLIBS"
// NOLINK-ASAN-NOT: ubsan_standalone
// NOLINK-ASAN: "-fsanitize=address,fuzzer-no-link"
// NOLINK-ASAN-NOT: ubsan_standalone
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -fsanitize=fuzzer-no-link /fsanitize=fuzzer /MT /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=NOLINK-FUZZ %s
// NOLINK-FUZZ: "--dependent-lib=clang_rt.fuzzer_MT-x86_64.lib"
// NOLINK-FUZZ-NOT: ubsan_standalone
// NOLINK-FUZZ: "-fsanitize=fuzzer,fuzzer-no-link"
// NOLINK-FUZZ-NOT: ubsan_standalone
// /fsanitize=address /fsanitize=fuzzer (cl takes one value per option).
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=address /fsanitize=fuzzer /MD /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=BOTH %s
// BOTH: "--linker-option=/INFERASANLIBS"
// BOTH: "--dependent-lib=clang_rt.fuzzer_MD-x86_64.lib"
// BOTH: "-fsanitize=address,fuzzer{{.*}}"

// A list is not a value (F208): cl 19.51 warns D9002 on /fsanitize=fuzzer,address
// and /fsanitize=address,fuzzer, ignores the option and compiles without any
// sanitizer (rc 0); so do we.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=fuzzer,address /MD /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefixes=LIST,LIST-FA %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=address,fuzzer /MD /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefixes=LIST,LIST-AF %s
// LIST-FA: D9002 {{.*}}'/fsanitize=fuzzer,address'
// LIST-AF: D9002 {{.*}}'/fsanitize=address,fuzzer'
// LIST-NOT: {{error D[0-9]+|error:}}
// LIST-NOT: INFERASANLIBS
// LIST-NOT: clang_rt.fuzzer
// LIST-NOT: "-fsanitize=

// /fsanitize-coverage= with '/', one kind per option; a kind without a counter
// (edge, trace-cmp alone) instruments nothing, as with cl.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize-coverage=inline-8bit-counters \
// RUN:   /fsanitize-coverage=trace-cmp /c -### -- %s 2>&1 | FileCheck --check-prefix=COV %s
// COV-NOT: unknown argument
// COV: "-fsanitize-coverage-type=3"
// COV: "-fsanitize-coverage-trace-cmp"
// COV: "-fsanitize-coverage-inline-8bit-counters"
// COV-NOT: ubsan_standalone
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

// The other kinds cl takes: trace-pc alone instruments; pc-table and
// indirect-calls go with a counter; no-prune is accepted.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize-coverage=trace-pc /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=COV-PC %s
// COV-PC-NOT: unknown argument
// COV-PC: "-fsanitize-coverage-trace-pc"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize-coverage=inline-8bit-counters \
// RUN:   /fsanitize-coverage=pc-table /fsanitize-coverage=indirect-calls /fsanitize-coverage=no-prune \
// RUN:   /fsanitize-coverage=func /c -### -- %s 2>&1 | FileCheck --check-prefix=COV-ALL %s
// COV-ALL-NOT: unknown argument
// COV-ALL: "-fsanitize-coverage-type=1"
// COV-ALL: "-fsanitize-coverage-indirect-calls"
// COV-ALL: "-fsanitize-coverage-inline-8bit-counters"
// COV-ALL: "-fsanitize-coverage-pc-table"
// COV-ALL: "-fsanitize-coverage-no-prune"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize-coverage=pc-table /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=COV-NONE %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize-coverage=indirect-calls /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=COV-NONE %s

// Values cl does not know, and comma lists, are ignored with a warning (cl: D9002).
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize-coverage=inline-8bit-counters \
// RUN:   /fsanitize-coverage=trace-gep /fsanitize-coverage=stack-depth /c -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=COV-UNK %s
// COV-UNK: warning: unknown argument ignored in clang-cl: '/fsanitize-coverage=trace-gep'
// COV-UNK: warning: unknown argument ignored in clang-cl: '/fsanitize-coverage=stack-depth'
// COV-UNK-NOT: error:
// COV-UNK: "-fsanitize-coverage-inline-8bit-counters"
// COV-UNK-NOT: -fsanitize-coverage-trace-gep
// COV-UNK-NOT: -fsanitize-coverage-stack-depth
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize-coverage=inline-8bit-counters,trace-cmp \
// RUN:   /c -### -- %s 2>&1 | FileCheck --check-prefix=COV-LIST %s
// COV-LIST: warning: unknown argument ignored in clang-cl: '/fsanitize-coverage=inline-8bit-counters,trace-cmp'
// COV-LIST-NOT: -fsanitize-coverage-inline-8bit-counters
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=fuzzer /fno-sanitize-coverage=trace-gep \
// RUN:   /c -### -- %s 2>&1 | FileCheck --check-prefix=NOCOV-UNK %s
// NOCOV-UNK: warning: unknown argument ignored in clang-cl: '/fno-sanitize-coverage=trace-gep'
// NOCOV-UNK: "-fsanitize-coverage-inline-8bit-counters"

// The driver's own link passes the libraries and tells lld-link not to infer them.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=fuzzer /MD -fuse-ld=lld -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=LINK-FUZZ %s
// LINK-FUZZ: lld-link
// The link names the file found in the resource directory, in either layout.
// LINK-FUZZ: "-wholearchive:{{.*}}clang_rt.fuzzer_MD{{(-x86_64)?}}.lib"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /fsanitize=address /MD -fuse-ld=lld -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=LINK-ASAN %s
// LINK-ASAN: lld-link
// LINK-ASAN: "{{.*}}clang_rt.asan_dynamic{{(-x86_64)?}}.lib"
// LINK-ASAN: "-wholearchive:{{.*}}clang_rt.asan_dynamic_runtime_thunk{{(-x86_64)?}}.lib"
// LINK-ASAN: "/INFERASANLIBS:NO"
