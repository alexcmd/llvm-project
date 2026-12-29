// CL-ANALYZE-ONLY: /analyze:only with /E, /EP or /P does nothing: cl 14.51
// (observed) ignores each source (D9027), prints its name and ends with D9021,
// all on stderr, with exit code 0 and no output.

// RUN: rm -rf %t && mkdir %t && cd %t
// RUN: %clang_cl /nologo /analyze:only /EP -- %s >ep.out 2>ep.err
// RUN: FileCheck %s --check-prefix=ERR --input-file=ep.err
// RUN: count 0 < ep.out
// RUN: %clang_cl /nologo /analyze:only /E -- %s >e.out 2>e.err
// RUN: FileCheck %s --check-prefix=ERR --input-file=e.err
// RUN: count 0 < e.out
// RUN: %clang_cl /nologo /analyze:only /P -- %s >p.out 2>p.err
// RUN: FileCheck %s --check-prefix=ERR --input-file=p.err
// RUN: count 0 < p.out
// RUN: not ls cl-analyze-only-preprocess.i
// ERR:      warning D9027 : source file '{{.*}}cl-analyze-only-preprocess.c' ignored
// ERR-NEXT: {{^}}cl-analyze-only-preprocess.c{{$}}
// ERR-NEXT: warning D9021 : no work to do
// ERR-NOT:  warning

// /analyze:only with /analyze- is refused, as cl 14.51 (measured) refuses it.
// RUN: not %clang_cl /nologo /analyze:only /analyze- /EP -- %s 2>&1 | FileCheck %s --check-prefix=OFF
// OFF:     error D8016 : '/analyze:only' and '/analyze-' command-line options are incompatible
// OFF-NOT: int cl_analyze_only
int cl_analyze_only;
