// openrt CL-ANALYZE: /analyze is a second pass over each source (cl 14.51,
// observed), here with the Clang Static Analyzer. The compile before it is the
// one without /analyze.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /analyze /O2 /showIncludes -- %s 2>&1 | FileCheck --check-prefix=ON %s
// ON-NOT: warning D
// ON: "-cc1"
// ON-SAME: "-emit-obj"
// ON-NOT: "-fms-analyze"
// ON-NOT: _PREFAST_
// ON: "-cc1"
// ON-SAME: "-analyze"
// ON-NOT: "-emit-obj"
// ON-NOT: "--show-includes"
// ON-SAME: "-D_PREFAST_=1"
// ON-SAME: "-analyzer-checker=core"
// ON-SAME: "-analyzer-output=msvc"
// ON-SAME: "-o" "cl-analyze.nativecodeanalysis.xml"
// ON-SAME: "-fms-analyze"

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /analyze- -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /E /analyze -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// OFF-NOT: warning
// OFF: "-cc1"
// OFF-NOT: "-fms-analyze"

// :only is the second pass alone, also without /c: nothing is linked.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -### /analyze:only -- %s 2>&1 | FileCheck --check-prefix=ONLY %s
// ONLY-NOT: "-emit-obj"
// ONLY-NOT: "-fsyntax-only"
// ONLY: "-cc1"
// ONLY-SAME: "-analyze"
// ONLY-SAME: "-fms-analyze"
// ONLY-NOT: "-cc1"
// ONLY-NOT: link.exe

// Every form cl knows turns the analysis on.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /analyze:quiet -- %s 2>&1 | FileCheck --check-prefix=QUIET %s
// QUIET-NOT: warning
// QUIET: "-fms-analyze-quiet"{{.*}}"-o" "cl-analyze.nativecodeanalysis.xml"{{.*}}"-fms-analyze"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /WX /analyze:WX- -- %s 2>&1 | FileCheck --check-prefix=NOWX %s
// NOWX-NOT: warning
// NOWX: "-analyze"{{.*}}"-Wno-error"{{.*}}"-fms-analyze"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /analyze:external- -- %s 2>&1 | FileCheck --check-prefix=NOEXT %s
// NOEXT-NOT: warning
// NOEXT: "-fms-analyze-no-external"{{.*}}"-fms-analyze"

// The log.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /analyze /Fox.obj -- %s 2>&1 | FileCheck --check-prefix=LOG '-DLOG=x.nativecodeanalysis.xml' %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /analyze:autolog -- %s 2>&1 | FileCheck --check-prefix=LOG '-DLOG=cl-analyze.pftlog' %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /analyze:autolog:ext .foo -- %s 2>&1 | FileCheck --check-prefix=LOG '-DLOG=cl-analyze.foo' %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /analyze:autolog:extfoo -- %s 2>&1 | FileCheck --check-prefix=LOG '-DLOG=cl-analyze.foo' %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /analyze:loga.xml -- %s 2>&1 | FileCheck --check-prefix=LOG '-DLOG=a.xml' %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /analyze:log a.xml -- %s 2>&1 | FileCheck --check-prefix=LOG '-DLOG=a.xml' %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /analyze:log:format:sarif -- %s 2>&1 | FileCheck --check-prefix=LOG '-DLOG=cl-analyze.nativecodeanalysis.sarif' %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /analyze:log:format:sarif /analyze:autolog -- %s 2>&1 | FileCheck --check-prefix=LOG '-DLOG=cl-analyze.nativecodeanalysis.sarif' %s
// LOG-NOT: warning
// LOG: "-analyzer-output=msvc"{{.*}} "-o" "[[LOG]]"{{.*}}"-fms-analyze"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /analyze:log- -- %s 2>&1 | FileCheck --check-prefix=NOLOG %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /analyze:autolog- -- %s 2>&1 | FileCheck --check-prefix=NOLOG %s
// NOLOG-NOT: warning
// NOLOG: "-analyzer-output=msvc"
// NOLOG-NOT: "-o"
// NOLOG-SAME: "-fms-analyze"

// One log for all sources; cl then drops /MP.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /MP2 /analyze:loga.xml -- %s %S/cl-eh.cpp 2>&1 | FileCheck --check-prefix=APPEND %s
// APPEND: warning D9030 : '/analyze:log'
// APPEND: "-o" "a.xml" "-fms-analyze"
// APPEND: "-o" "a.xml" "-fms-analyze-append" "-fms-analyze"

// _PREFAST_ of the user.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /analyze /D_PREFAST_=7 -- %s 2>&1 | FileCheck --check-prefix=SEVEN %s
// SEVEN: "-emit-obj"{{.*}}"-D" "_PREFAST_=7"
// SEVEN: "-analyze"{{.*}}"-D" "_PREFAST_=7"
// SEVEN-NOT: "-D_PREFAST_=1"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /analyze /U_PREFAST_ -- %s 2>&1 | FileCheck --check-prefix=UNDEF %s
// UNDEF: "-emit-obj"{{.*}}"-U" "_PREFAST_"
// UNDEF: "-analyze"
// UNDEF-NOT: "-U" "_PREFAST_"
// UNDEF: "-D_PREFAST_=1"

// Options that cannot be honoured say so, and leave the analysis on.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /analyze:ruleset a.ruleset -- %s 2>&1 | FileCheck --check-prefix=GAP '-DOPT=/analyze:ruleseta.ruleset' %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /analyze:external:ruleseta.ruleset -- %s 2>&1 | FileCheck --check-prefix=GAP '-DOPT=/analyze:external:ruleseta.ruleset' %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /analyze:rulesetdirectory . -- %s 2>&1 | FileCheck --check-prefix=GAP '-DOPT=/analyze:rulesetdirectory.' %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /analyze:projectdirectory . -- %s 2>&1 | FileCheck --check-prefix=GAP '-DOPT=/analyze:projectdirectory.' %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /analyze:plugin EspXEngine.dll -- %s 2>&1 | FileCheck --check-prefix=GAP '-DOPT=/analyze:pluginEspXEngine.dll' %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /analyze:stacksize 100 -- %s 2>&1 | FileCheck --check-prefix=GAP '-DOPT=/analyze:stacksize100' %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /analyze:max_paths5 -- %s 2>&1 | FileCheck --check-prefix=GAP '-DOPT=/analyze:max_paths5' %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /analyze:log:includesuppressed -- %s 2>&1 | FileCheck --check-prefix=GAP '-DOPT=/analyze:log:includesuppressed' %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /analyze:log:compilerwarnings -- %s 2>&1 | FileCheck --check-prefix=GAP '-DOPT=/analyze:log:compilerwarnings' %s
// GAP: warning: '[[OPT]]' has no effect: the code analysis of this compiler does not support it
// GAP: "-fms-analyze"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /analyze:ruleset a.ruleset /analyze- -- %s 2>&1 | FileCheck --check-prefix=GAPOFF %s
// GAPOFF-NOT: has no effect
// GAPOFF: "-cc1"

// A word cl does not know is D9002, but turns the analysis on.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /analyze:foo -- %s 2>&1 | FileCheck --check-prefix=UNKNOWN %s
// UNKNOWN: warning D9002 : skipping unrecognized option '/analyze:foo'
// UNKNOWN: "-fms-analyze"

// The last one wins; /analyze- forgets the others.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /analyze /analyze- -- %s 2>&1 | FileCheck --check-prefix=OVER1 %s
// OVER1: D9025 : overriding '/analyze' with '/analyze-'
// OVER1-NOT: "-fms-analyze"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /analyze:quiet /analyze- /analyze -- %s 2>&1 | FileCheck --check-prefix=OVER2 %s
// OVER2: D9025 : overriding '/analyze:quiet' with '/analyze-'
// OVER2: D9025 : overriding '/analyze-' with '/analyze'
// OVER2-NOT: "-fms-analyze-quiet"
// OVER2: "-fms-analyze"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /analyze:quiet /analyze:quiet- /analyze:log:format:sarif /analyze:log:format:xml -- %s 2>&1 | FileCheck --check-prefix=OVER3 %s
// OVER3: D9025 : overriding '/analyze:quiet' with '/analyze:quiet-'
// OVER3: D9025 : overriding '/analyze:log:format:sarif' with '/analyze:log:format:xml'

// Wrong combinations and values.
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c -### /analyze:only /analyze- -- %s 2>&1 | FileCheck --check-prefix=BAD '-DA=/analyze:only' '-DB=/analyze-' %s
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c -### /analyze- /analyze:only -- %s 2>&1 | FileCheck --check-prefix=BAD '-DA=/analyze-' '-DB=/analyze:only' %s
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c -### /analyze:loga.xml /analyze:autolog -- %s 2>&1 | FileCheck --check-prefix=BAD '-DA=/analyze:loga.xml' '-DB=/analyze:autolog' %s
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c -### /analyze:autolog /analyze:log- -- %s 2>&1 | FileCheck --check-prefix=BAD '-DA=/analyze:autolog' '-DB=/analyze:log-' %s
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c -### /analyze:autolog:ext.x /analyze:autolog- -- %s 2>&1 | FileCheck --check-prefix=BAD '-DA=/analyze:autolog:ext.x' '-DB=/analyze:autolog-' %s
// BAD-NOT: D9025
// BAD: error D8016 : '[[A]]' and '[[B]]' command-line options are incompatible
// BAD-NOT: D8016
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c -### /analyze:log /W4 -- %s 2>&1 | FileCheck --check-prefix=NOVALUE %s
// NOVALUE: D8004 : '/analyze:log' requires an argument
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c -### /analyze:max_paths abc -- %s 2>&1 | FileCheck --check-prefix=NUMBER %s
// NUMBER: fatal error C1049: 'abc' of '/analyze:max_paths' is not a valid number

// clang's tools ask for one compile.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c -### /analyze -fsyntax-only -- %s 2>&1 | FileCheck --check-prefix=TOOL %s
// TOOL: "-fsyntax-only"
// TOOL-NOT: "-cc1"

int main() { return 0; }
