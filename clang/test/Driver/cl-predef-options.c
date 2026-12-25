// CL-PREDEF-SET: the macros cl 14.51 predefines for its options (measured with
// /PD), ahead of the user's /D and /U and only without the clang identity.

// DEFINE: %{cl} = %clang_cl --target=x86_64-pc-windows-msvc /c -###
// DEFINE: %{cl32} = %clang_cl --target=i686-pc-windows-msvc /c -###

// RUN: %{cl} -- %s 2>&1 | FileCheck --check-prefix=NONE %s
// RUN: %{cl} /fp:precise /fp:fast /guard:cf /guard:cf- /sdl /sdl- /source-charset:utf-8 \
// RUN:   /favor:blend /openmp /openmp- /kernel -- %s 2>&1 | FileCheck --check-prefix=NONE %s
// RUN: %{cl} /fp:precise /guard:cf /sdl /utf-8 /favor:INTEL64 /openmp:llvm /Za /TP \
// RUN:   /clang:-fms-clang-identity -- %s 2>&1 | FileCheck --check-prefix=NONE %s
// RUN: %{cl} /guard:ehcont /guard:cf /guard:cf- -- %s 2>&1 | FileCheck --check-prefix=NONE %s
// RUN: %{cl} /guard:cf /guard:ehcont /guard:cf- -- %s 2>&1 | FileCheck --check-prefix=GUARD %s
// GUARD: "-D_CONTROL_FLOW_GUARD=1"
// NONE-NOT: "-D_M_FP_PRECISE
// NONE-NOT: "-D_CONTROL_FLOW_GUARD
// NONE-NOT: "-D_GUARDOVERFLOW_CRT_ALLOCATORS
// NONE-NOT: "-D_UTF8
// NONE-NOT: "-D_NO_PREFETCHW
// NONE-NOT: "-D__ATOM__
// NONE-NOT: "-D__AVX10_VER__
// NONE-NOT: "-D_OPENMP
// NONE-NOT: "-U_MSC_EXTENSIONS"
// NONE-NOT: "-U__STDC_NO_ATOMICS__"

// RUN: %{cl} /fp:strict /fp:precise /guard:cf /d2guardnochecks /sdl /utf-8 -D_UTF8=2 -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=SET %s
// SET: "-D_M_FP_PRECISE=1" "-D_CONTROL_FLOW_GUARD=1" "-D_GUARDOVERFLOW_CRT_ALLOCATORS=1" "-D_UTF8=1"
// SET: "-D" "_UTF8=2"

// RUN: %{cl} /arch:SSE2 -- %s 2>&1 | FileCheck --check-prefix=PREFETCHW %s
// RUN: %{cl} /arch:AVX2 /favor:AMD64 -- %s 2>&1 | FileCheck --check-prefix=PREFETCHW %s
// RUN: %{cl} /favor:INTEL64 -- %s 2>&1 | FileCheck --check-prefix=PREFETCHW %s
// PREFETCHW: "-D_NO_PREFETCHW=1"
// RUN: %{cl32} /arch:AVX2 /favor:INTEL64 -- %s 2>&1 | FileCheck --check-prefix=NONE %s
// RUN: %{cl} /favor:INTEL64 /favor:ATOM -- %s 2>&1 | FileCheck --check-prefix=ATOM %s
// ATOM-NOT: _NO_PREFETCHW
// ATOM: "-D__ATOM__=1"
// RUN: %{cl32} /arch:AVX10.2 -- %s 2>&1 | FileCheck --check-prefix=AVX10 %s
// AVX10: "-D__AVX10_VER__=2"

// RUN: %{cl} /openmp -- %s 2>&1 | FileCheck --check-prefix=OMP %s
// RUN: %{cl} /openmp:llvm /openmp:experimental -- %s 2>&1 | FileCheck --check-prefix=OMPLE %s
// RUN: %{cl} /openmp:experimental /openmp:llvm -- %s 2>&1 | FileCheck --check-prefix=OMPL %s
// RUN: %{cl} /openmp:llvm /openmp- /openmp -- %s 2>&1 | FileCheck --check-prefix=OMP %s
// OMP: "-U_OPENMP" "-D_OPENMP=200203"
// OMP-NOT: _OPENMP_LLVM_RUNTIME
// OMPLE: "-U_OPENMP" "-D_OPENMP=2019" "-D_OPENMP_LLVM_RUNTIME=1"
// OMPL: "-U_OPENMP" "-D_OPENMP=200203" "-D_OPENMP_LLVM_RUNTIME=1"

// RUN: %{cl} /Za -- %s 2>&1 | FileCheck --check-prefix=ZA %s
// ZA: "-U_MSC_EXTENSIONS"
// RUN: %{cl} /std:c17 /experimental:c11atomics -- %s 2>&1 | FileCheck --check-prefix=ATOMICS %s
// ATOMICS-NOT: warning: argument unused
// ATOMICS: "-U__STDC_NO_ATOMICS__"

// /kernel: static locals without the runtime's _Init_thread_header, also with
// /Zc:threadSafeInit.
// RUN: %{cl} /TP /kernel -- %s 2>&1 | FileCheck --check-prefix=KERNEL %s
// RUN: %{cl} /TP /kernel /Zc:threadSafeInit -- %s 2>&1 | FileCheck --check-prefix=KERNEL %s
// KERNEL: "-fno-threadsafe-statics"
