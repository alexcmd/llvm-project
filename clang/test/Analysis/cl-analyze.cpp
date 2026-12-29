// openrt CL-ANALYZE: what clang-cl /analyze reports and writes. The numbers are
// those cl 14.51 gives on the same lines (observed); a finding without one names
// the checker.
// REQUIRES: staticanalyzer, x86-registered-target
// RUN: rm -rf %t && mkdir -p %t

// The object is the one of a compile without /analyze.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Brepro /W0 /Fo%t/plain.obj -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Brepro /W0 /analyze:log%t/a.xml /Fo%t/a.obj -- %s >%t/a.txt 2>&1
// RUN: FileCheck --match-full-lines --implicit-check-not=warning %s < %t/a.txt
// RUN: cmp %t/plain.obj %t/a.obj
// RUN: FileCheck --check-prefix=XML %s < %t/a.xml

// CHECK: {{.*[\\/]}}cl-analyze.cpp(101) : warning C6011: {{.*}} : Lines: {{.*}}101
// CHECK: {{.*[\\/]}}cl-analyze.cpp(106) : warning C6001: {{.*}} : Lines: {{.*}}106
// CHECK: {{.*[\\/]}}cl-analyze.cpp(112) : warning C6001: {{.*}} : Lines: {{.*}}112
// CHECK: {{.*[\\/]}}cl-analyze.cpp(117) : warning C6385: {{.*}} : Lines: {{.*}}117
// CHECK: {{.*[\\/]}}cl-analyze.cpp(121) : warning C6386: {{.*}} : Lines: {{.*}}121
// CHECK: {{.*[\\/]}}cl-analyze.cpp(125) : warning: {{.*}} [core.DivideZero] : Lines: {{.*}}125

// XML: <?xml version="1.0" encoding="UTF-8"?>
// XML-NEXT: <DEFECTS>
// XML: <FILENAME>cl-analyze.cpp</FILENAME>
// XML-NEXT: <LINE>101</LINE>
// XML: <DEFECTCODE>6011</DEFECTCODE>
// XML: <FUNCTION>null</FUNCTION>
// XML-NEXT: <DECORATED>?null@@YAHPEAH@Z</DECORATED>
// XML-NEXT: <FUNCLINE>99</FUNCLINE>
// XML: <KEYEVENT>
// XML: </DEFECT>
// XML: <DEFECTCODE>core.DivideZero</DEFECTCODE>
// XML: </DEFECTS>

// SARIF.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /W0 /analyze:only /analyze:log:format:sarif /analyze:log%t/a.sarif -- %s >%t/s.txt 2>&1
// RUN: FileCheck --match-full-lines --implicit-check-not=warning %s < %t/s.txt
// RUN: %python -c "import json,sys; d=json.load(open(sys.argv[1],encoding='utf8')); print(d['version'], [r['ruleId'] for r in d['runs'][0]['results']])" %t/a.sarif | FileCheck --check-prefix=SARIF %s
// SARIF: 2.1.0 ['C6011', 'C6001', 'C6001', 'C6385', 'C6386', 'core.DivideZero']

// :quiet writes the log alone, /WX and /we have no effect on it.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /W0 /WX /we6011 /analyze:quiet /analyze:log%t/q.xml /Fo%t/q.obj -- %s 2>&1 | FileCheck --allow-empty --check-prefix=NONE %s
// NONE-NOT: {{warning|error}}
// RUN: FileCheck --check-prefix=XML %s < %t/q.xml

// /wd and the pragma take a finding out of the output and the log.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /W0 /wd6011 /analyze /DDISABLE /Fo%t/w.obj -- %s >%t/w.txt 2>&1
// RUN: FileCheck --check-prefix=WD --implicit-check-not=C60 %s < %t/w.txt
// RUN: FileCheck --check-prefix=WDXML --implicit-check-not=6011 --implicit-check-not=6001 %s < %t/w.nativecodeanalysis.xml
// WD: warning C6385:
// WD: warning C6386:
// WD: [core.DivideZero]
// WDXML: <DEFECTCODE>6385</DEFECTCODE>
// WDXML: <DEFECTCODE>6386</DEFECTCODE>

// With /WX the text of C2220 comes first, then the first finding, and no object is written.
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /W0 /WX /analyze /Fo%t/x.obj -- %s >%t/x.txt 2>&1
// RUN: FileCheck --check-prefix=WX %s < %t/x.txt
// RUN: not ls %t/x.obj
// WX: error C2220: the following warning is treated as an error
// WX: warning C6011:
// WX-NOT: C6001
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /W0 /WX /analyze:WX- /Fo%t/y.obj -- %s >%t/y.txt 2>&1
// RUN: FileCheck --match-full-lines --implicit-check-not="treated as an error" %s < %t/y.txt

// /we6011: that one is an error, the rest are warnings.
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /W0 /we6011 /analyze /Fo%t/z.obj -- %s >%t/z.txt 2>&1
// RUN: FileCheck --check-prefix=WE %s < %t/z.txt
// WE: cl-analyze.cpp(101) : error C6011:
// WE: warning C6001:

// The compile's own warnings come once, _PREFAST_ is there in the second pass
// only, and the errors of that pass are shown.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /W3 /analyze /DWARN /wd6001 /wd6011 /Fo%t/o.obj -- %s >%t/o.txt 2>&1
// RUN: FileCheck --check-prefix=ONCE %s < %t/o.txt
// ONCE: compile pass
// ONCE-NOT: compile pass
// ONCE-NOT: analysis pass
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /W0 /analyze /DERROR /Fo%t/e.obj -- %s 2>&1 | FileCheck --check-prefix=ERR %s
// ERR: only in the analysis

#ifdef DISABLE
#pragma warning(disable : 6001)
#endif
#ifdef WARN
#ifdef _PREFAST_
#pragma message("analysis pass")
#else
#pragma message("compile pass")
#endif
#endif
#if defined(ERROR) && defined(_PREFAST_)
#error only in the analysis
#endif

#line 98
extern "C" void *__cdecl malloc(size_t); extern "C" void __cdecl free(void *);
int null(int *p) {
  if (!p)
    return *p;
  return 0;
}
int uninit(bool b) {
  int x;
  return x + b;
}
int released() {
  int *p = (int *)malloc(sizeof(int));
  if (!p) return 0;
  free(p);
  return *p;
}

int readPast() {
  int a[4] = {1, 2, 3, 4};
  return a[4];
}
void writePast(int *out) {
  int a[4] = {1, 2, 3, 4};
  a[4] = 1;
  *out = a[0];
}
int zero(int d) {
  return d ? 0 : 1 / d;
}
