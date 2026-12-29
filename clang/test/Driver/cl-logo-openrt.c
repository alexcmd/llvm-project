// LOGO-OPENRT (user decision 2026-12-21): clang-cl names itself "clang-cl
// openrt", never a Microsoft product and not plain clang. Shape and cases are
// cl 19.51's (observed): two lines and an empty one on stderr in every run
// without /nologo (/?, /E, /EP, /P, /Zs, /Bv, errors too); line 1 ends in
// "for <arch>". The build part is the payload version from <bin>\..\manifest.json
// "version", else the fork commit.

// RUN: rm -rf %t && split-file %s %t

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /E -- %t/a.c 2>&1 >/dev/null | FileCheck %s --check-prefix=X64
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /EP -- %t/a.c 2>&1 >/dev/null | FileCheck %s --check-prefix=X64
// RUN: cd %t && %clang_cl --target=x86_64-pc-windows-msvc /P -- %t/a.c 2>&1 | FileCheck %s --check-prefix=X64
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs -- %t/a.c 2>&1 | FileCheck %s --check-prefix=X64
// X64: {{^}}clang-cl openrt version {{[0-9]+\.[0-9]+\.[0-9]+}}{{( \([^)]+\))?}} for x64{{$}}
// X64-NEXT: {{^}}Copyright (C) LLVM Project and openrt contributors. Apache-2.0 WITH LLVM-exception.{{$}}
// X64-EMPTY:
// X64-NOT: Microsoft

// RUN: %clang_cl --target=i686-pc-windows-msvc /Zs -- %t/a.c 2>&1 | FileCheck %s --check-prefix=X86
// X86: {{^}}clang-cl openrt version {{.+}} for x86{{$}}
// X86-NEXT: {{^}}Copyright (C)

// No logo with /nologo: only the source file name, as cl prints it (observed,
// cl 19.51 /nologo /Zs: "a.c").
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs -- %t/a.c 2>&1 | FileCheck %s --check-prefix=NOLOGO --match-full-lines --strict-whitespace
// NOLOGO:a.c
// NOLOGO-NOT:{{.}}

// The payload version of the install, from manifest.json; else the commit.
// RUN: mkdir -p %t/openrt-9/bin %t/plain/bin
// RUN: cp %t/manifest.json %t/openrt-9/manifest.json
// RUN: %clang_cl -ccc-install-dir %t/openrt-9/bin --target=x86_64-pc-windows-msvc /Zs -- %t/a.c 2>&1 | FileCheck %s --check-prefix=PAYLOAD
// PAYLOAD: {{^}}clang-cl openrt version {{[0-9]+\.[0-9]+\.[0-9]+}} (0.9.17) for x64{{$}}
// RUN: %clang_cl -ccc-install-dir %t/plain/bin --target=x86_64-pc-windows-msvc /Zs -- %t/a.c 2>&1 | FileCheck %s --check-prefix=COMMIT
// COMMIT: {{^}}clang-cl openrt version {{[0-9]+\.[0-9]+\.[0-9]+( \([0-9a-f]{1,12}\))?}} for x64{{$}}

// F237: a clang-cl copied out of its install, or one whose manifest.json does
// not give a plain version (or is some other product's): the same two lines
// without a payload version, nothing else, the exit code of the compile.
// RUN: %python %t/manifests.py %t/copy
// RUN: %clang_cl -ccc-install-dir %t/copy/missing/bin --target=x86_64-pc-windows-msvc /Zs -- %t/a.c >%t/copy.out 2>&1
// RUN: FileCheck %s --check-prefix=COPY --match-full-lines --input-file=%t/copy.out
// RUN: %clang_cl -ccc-install-dir %t/copy/empty/bin --target=x86_64-pc-windows-msvc /Zs -- %t/a.c >%t/copy.out 2>&1
// RUN: FileCheck %s --check-prefix=COPY --match-full-lines --input-file=%t/copy.out
// RUN: %clang_cl -ccc-install-dir %t/copy/truncated/bin --target=x86_64-pc-windows-msvc /Zs -- %t/a.c >%t/copy.out 2>&1
// RUN: FileCheck %s --check-prefix=COPY --match-full-lines --input-file=%t/copy.out
// RUN: %clang_cl -ccc-install-dir %t/copy/nonjson/bin --target=x86_64-pc-windows-msvc /Zs -- %t/a.c >%t/copy.out 2>&1
// RUN: FileCheck %s --check-prefix=COPY --match-full-lines --input-file=%t/copy.out
// RUN: %clang_cl -ccc-install-dir %t/copy/nokey/bin --target=x86_64-pc-windows-msvc /Zs -- %t/a.c >%t/copy.out 2>&1
// RUN: FileCheck %s --check-prefix=COPY --match-full-lines --input-file=%t/copy.out
// RUN: %clang_cl -ccc-install-dir %t/copy/number/bin --target=x86_64-pc-windows-msvc /Zs -- %t/a.c >%t/copy.out 2>&1
// RUN: FileCheck %s --check-prefix=COPY --match-full-lines --input-file=%t/copy.out
// RUN: %clang_cl -ccc-install-dir %t/copy/blank/bin --target=x86_64-pc-windows-msvc /Zs -- %t/a.c >%t/copy.out 2>&1
// RUN: FileCheck %s --check-prefix=COPY --match-full-lines --input-file=%t/copy.out
// RUN: %clang_cl -ccc-install-dir %t/copy/newline/bin --target=x86_64-pc-windows-msvc /Zs -- %t/a.c >%t/copy.out 2>&1
// RUN: FileCheck %s --check-prefix=COPY --match-full-lines --input-file=%t/copy.out
// RUN: %clang_cl -ccc-install-dir %t/copy/path/bin --target=x86_64-pc-windows-msvc /Zs -- %t/a.c >%t/copy.out 2>&1
// RUN: FileCheck %s --check-prefix=COPY --match-full-lines --input-file=%t/copy.out
// RUN: %clang_cl -ccc-install-dir %t/copy/foreign/bin --target=x86_64-pc-windows-msvc /Zs -- %t/a.c >%t/copy.out 2>&1
// RUN: FileCheck %s --check-prefix=COPY --match-full-lines --input-file=%t/copy.out
// RUN: %clang_cl -ccc-install-dir %t/copy/deep/bin --target=x86_64-pc-windows-msvc /Zs -- %t/a.c >%t/copy.out 2>&1
// RUN: FileCheck %s --check-prefix=COPY --match-full-lines --input-file=%t/copy.out
// COPY-NOT: {{.}}
// COPY: clang-cl openrt version {{[0-9]+\.[0-9]+\.[0-9]+( \([0-9a-f]{1,12}\))?}} for x64
// COPY-NEXT: Copyright (C) LLVM Project and openrt contributors. Apache-2.0 WITH LLVM-exception.
// COPY-EMPTY:
// COPY-NEXT: a.c
// COPY-NOT: {{.}}

// /?: the logo on stderr is the header; the option list (stdout) has no
// "OVERVIEW:" line in cl mode. The clang driver keeps it.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc "/?" 2>%t/help.err >%t/help.out
// RUN: FileCheck %s --check-prefix=X64 --input-file=%t/help.err
// B18: every line of the option list ends with CRLF, as cl's (19.51, stdout).
// RUN: %python -c "import sys; d = open(sys.argv[1], 'rb').read(); sys.exit(not (d.count(b'\n') > 50 and d.count(b'\n') == d.count(b'\r\n')))" %t/help.out
// RUN: FileCheck %s --check-prefix=HELP --input-file=%t/help.out
// HELP-NOT: OVERVIEW
// HELP: {{^}}USAGE: {{.+}} [options] file...
// HELP: CL.EXE COMPATIBILITY OPTIONS
// F228: the usage line names the program as invoked (argv[0]), e.g. "cl.exe"
// through a cl alias, not the image's own file name.
// RUN: %python %t/as.py cl.exe %clang_cl --target=x86_64-pc-windows-msvc "/?" 2>/dev/null \
// RUN:   | FileCheck %s --check-prefix=AS-CL
// AS-CL: {{^}}USAGE: cl.exe [options] file...
// RUN: %clang -help | FileCheck %s --check-prefix=GNU-HELP
// GNU-HELP: {{^}}OVERVIEW: clang LLVM compiler

// The link step: cl passes /nologo to the linker only when it has /nologo
// itself, so without it the linker prints its logo (stdout), as link.exe does
// under cl. The clang driver always passes it.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -fuse-ld=lld -### -- %t/a.c 2>&1 | FileCheck %s --check-prefix=LINK-LOGO
// LINK-LOGO: lld-link
// LINK-LOGO-NOT: "-nologo"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -fuse-ld=lld /nologo -### -- %t/a.c 2>&1 | FileCheck %s --check-prefix=LINK-NOLOGO
// RUN: %clang --target=x86_64-pc-windows-msvc -fuse-ld=lld -### %t/a.c 2>&1 | FileCheck %s --check-prefix=LINK-NOLOGO
// LINK-NOLOGO: lld-link{{.*}}" "-nologo"

//--- a.c
int f(void) { return 0; }
//--- manifest.json
{"version": "0.9.17", "toolchain": false}
//--- manifests.py
import os, sys
# manifests.py <dir>: one root per case, <dir>/<case>/bin and manifest.json.
CASES = {
    'missing': None,
    'empty': b'',
    'truncated': b'{"toolchain": false, "version": "0.9',
    'nonjson': b'not json\n',
    'nokey': b'{"toolchain": false}',
    'number': b'{"toolchain": false, "version": 17}',
    'blank': b'{"toolchain": false, "version": " "}',
    'newline': b'{"toolchain": false, "version": "0.9.17\\r\\n1"}',
    'path': b'{"toolchain": false, "version": "C:\\\\0.9.17\\\\x"}',
    'foreign': b'{"manifest_version": 3, "version": "0.9.17"}',
    'deep': b'{"toolchain": false, "x": ' + b'[' * 200000,
}
for name, data in CASES.items():
    os.makedirs(os.path.join(sys.argv[1], name, 'bin'))
    if data is not None:
        with open(os.path.join(sys.argv[1], name, 'manifest.json'), 'wb') as f:
            f.write(data)
//--- as.py
import subprocess, sys
# as.py <argv0> <program> <args>: runs <program> with argv[0] = <argv0>.
sys.exit(subprocess.run([sys.argv[1]] + sys.argv[3:], executable=sys.argv[2]).returncode)
