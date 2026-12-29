// BIN-RELATIVE-LOOKUP: an openrt-<ver> layout around the driver
// (<bin>\..\manifest.json) supplies <root>\include and <root>\lib\<arch> as if
// /vctoolsdir:<root> were given; manifest.json sdk.root/sdk.version supply the
// Windows SDK when /winsdkdir is absent.

// RUN: rm -rf %t
// RUN: split-file %s %t
// RUN: mkdir -p %t/openrt-0.8/bin %t/openrt-0.8/manifest.json

// Layout found: include and lib\x64 from the layout root.
// RUN: env -u INCLUDE -u EXTERNAL_INCLUDE -u LIB -u VCToolsInstallDir -u VCINSTALLDIR \
// RUN:   %clang_cl -ccc-install-dir %t/openrt-1.0/bin --target=x86_64-pc-windows-msvc \
// RUN:   -fuse-ld=lld -### -- %t/foo.c 2>&1 | FileCheck %s --check-prefix=LAYOUT
// LAYOUT: "-internal-isystem" "[[ROOT:[^"]*]]{{/|\\\\}}openrt-1.0{{/|\\\\}}include"
// LAYOUT: "-libpath:[[ROOT]]{{/|\\\\}}openrt-1.0{{/|\\\\}}lib{{/|\\\\}}x64"

// Empty %INCLUDE%/%LIB% count as unset.
// RUN: env -u EXTERNAL_INCLUDE -u VCToolsInstallDir -u VCINSTALLDIR INCLUDE= LIB= \
// RUN:   %clang_cl -ccc-install-dir %t/openrt-1.0/bin --target=x86_64-pc-windows-msvc \
// RUN:   -fuse-ld=lld -### -- %t/foo.c 2>&1 | FileCheck %s --check-prefix=LAYOUT

// Other arch: lib\<arch> as in the VS2017+ layout.
// RUN: env -u INCLUDE -u EXTERNAL_INCLUDE -u LIB -u VCToolsInstallDir -u VCINSTALLDIR \
// RUN:   %clang_cl -ccc-install-dir %t/openrt-1.0/bin --target=aarch64-pc-windows-msvc \
// RUN:   -fuse-ld=lld -### -- %t/foo.c 2>&1 | FileCheck %s --check-prefix=ARM64
// ARM64: "-libpath:{{[^"]*}}openrt-1.0{{/|\\\\}}lib{{/|\\\\}}arm64"

// %INCLUDE% or %LIB% set: the layout is not used.
// RUN: env -u EXTERNAL_INCLUDE -u LIB -u VCToolsInstallDir -u VCINSTALLDIR INCLUDE=%t/envinc \
// RUN:   %clang_cl -ccc-install-dir %t/openrt-1.0/bin --target=x86_64-pc-windows-msvc \
// RUN:   -fuse-ld=lld -### -- %t/foo.c 2>&1 | FileCheck %s --check-prefix=NOLAYOUT
// RUN: env -u INCLUDE -u EXTERNAL_INCLUDE -u VCToolsInstallDir -u VCINSTALLDIR LIB=%t/envlib \
// RUN:   %clang_cl -ccc-install-dir %t/openrt-1.0/bin --target=x86_64-pc-windows-msvc \
// RUN:   -fuse-ld=lld -### -- %t/foo.c 2>&1 | FileCheck %s --check-prefix=NOLAYOUT
// NOLAYOUT-NOT: openrt-1.0{{/|\\\\}}include"
// NOLAYOUT-NOT: openrt-1.0{{/|\\\\}}lib{{/|\\\\}}x64"

// /vctoolsdir wins over the layout.
// RUN: env -u INCLUDE -u EXTERNAL_INCLUDE -u LIB -u VCToolsInstallDir -u VCINSTALLDIR \
// RUN:   %clang_cl -ccc-install-dir %t/openrt-1.0/bin --target=x86_64-pc-windows-msvc \
// RUN:   /vctoolsdir %t/vc -fuse-ld=lld -### -- %t/foo.c 2>&1 \
// RUN:   | FileCheck %s --check-prefix=VCTOOLSDIR
// VCTOOLSDIR-NOT: openrt-1.0{{/|\\\\}}include"
// VCTOOLSDIR: "-internal-isystem" "{{[^"]*}}{{/|\\\\}}vc{{/|\\\\}}include"
// VCTOOLSDIR-NOT: openrt-1.0{{/|\\\\}}lib
// VCTOOLSDIR: "-libpath:{{[^"]*}}{{/|\\\\}}vc{{/|\\\\}}lib{{/|\\\\}}x64"
// VCTOOLSDIR-NOT: openrt-1.0{{/|\\\\}}lib

// No manifest.json (or manifest.json is a directory): no layout.
// RUN: env -u INCLUDE -u EXTERNAL_INCLUDE -u LIB -u VCToolsInstallDir -u VCINSTALLDIR \
// RUN:   %clang_cl -ccc-install-dir %t/openrt-0.9/bin --target=x86_64-pc-windows-msvc \
// RUN:   -fuse-ld=lld -### -- %t/foo.c 2>&1 | FileCheck %s --check-prefix=NOMANIFEST
// RUN: env -u INCLUDE -u EXTERNAL_INCLUDE -u LIB -u VCToolsInstallDir -u VCINSTALLDIR \
// RUN:   %clang_cl -ccc-install-dir %t/openrt-0.8/bin --target=x86_64-pc-windows-msvc \
// RUN:   -fuse-ld=lld -### -- %t/foo.c 2>&1 | FileCheck %s --check-prefix=NOMANIFEST
// NOMANIFEST-NOT: openrt-0.{{[89]}}{{/|\\\\}}include"
// NOMANIFEST-NOT: openrt-0.{{[89]}}{{/|\\\\}}lib

// manifest.json sdk.root (relative to the layout root) and sdk.version select
// the Windows SDK and UCRT (no stdlib.h in <root>\include).
// RUN: env -u INCLUDE -u EXTERNAL_INCLUDE -u LIB -u VCToolsInstallDir -u VCINSTALLDIR \
// RUN:   %clang_cl -ccc-install-dir %t/openrt-2.0/bin --target=x86_64-pc-windows-msvc \
// RUN:   -fuse-ld=lld -### -- %t/foo.c 2>&1 | FileCheck %s --check-prefix=SDK
// SDK: "-internal-isystem" "[[ROOT:[^"]*]]{{/|\\\\}}openrt-2.0{{/|\\\\}}include"
// SDK: "-internal-isystem" "[[ROOT]]{{/|\\\\}}openrt-2.0{{/|\\\\}}atlmfc{{/|\\\\}}include"
// SDK: "-internal-isystem" "[[ROOT]]{{/|\\\\}}kits{{/|\\\\}}10{{/|\\\\}}Include{{/|\\\\}}10.0.11111.0{{/|\\\\}}ucrt"
// SDK: "-internal-isystem" "[[ROOT]]{{/|\\\\}}kits{{/|\\\\}}10{{/|\\\\}}Include{{/|\\\\}}10.0.11111.0{{/|\\\\}}shared"
// SDK: "-internal-isystem" "[[ROOT]]{{/|\\\\}}kits{{/|\\\\}}10{{/|\\\\}}Include{{/|\\\\}}10.0.11111.0{{/|\\\\}}um"
// SDK: "-internal-isystem" "[[ROOT]]{{/|\\\\}}kits{{/|\\\\}}10{{/|\\\\}}Include{{/|\\\\}}10.0.11111.0{{/|\\\\}}winrt"
// SDK: "-libpath:[[ROOT]]{{/|\\\\}}openrt-2.0{{/|\\\\}}lib{{/|\\\\}}x64"
// SDK: "-libpath:[[ROOT]]{{/|\\\\}}openrt-2.0{{/|\\\\}}atlmfc{{/|\\\\}}lib{{/|\\\\}}x64"
// SDK: "-libpath:[[ROOT]]{{/|\\\\}}kits{{/|\\\\}}10{{/|\\\\}}Lib{{/|\\\\}}10.0.11111.0{{/|\\\\}}ucrt{{/|\\\\}}x64"
// SDK: "-libpath:[[ROOT]]{{/|\\\\}}kits{{/|\\\\}}10{{/|\\\\}}Lib{{/|\\\\}}10.0.11111.0{{/|\\\\}}um{{/|\\\\}}x64"

// /winsdkdir wins over manifest.json sdk.* (version is not taken either).
// RUN: env -u INCLUDE -u EXTERNAL_INCLUDE -u LIB -u VCToolsInstallDir -u VCINSTALLDIR \
// RUN:   %clang_cl -ccc-install-dir %t/openrt-2.0/bin --target=x86_64-pc-windows-msvc \
// RUN:   /winsdkdir %t/otherkits -fuse-ld=lld -### -- %t/foo.c 2>&1 \
// RUN:   | FileCheck %s --check-prefix=WINSDKDIR
// WINSDKDIR: "-internal-isystem" "{{[^"]*}}openrt-2.0{{/|\\\\}}include"
// WINSDKDIR-NOT: 10.0.11111.0
// WINSDKDIR: "-internal-isystem" "{{[^"]*}}otherkits{{/|\\\\}}Include{{/|\\\\}}10.0.33333.0{{/|\\\\}}um"
// WINSDKDIR-NOT: 10.0.11111.0
// WINSDKDIR: "-libpath:{{[^"]*}}otherkits{{/|\\\\}}Lib{{/|\\\\}}10.0.33333.0{{/|\\\\}}um{{/|\\\\}}x64"

// F237: a manifest.json with a UTF-8 BOM (PowerShell 5.1 writes one) is read as
// one without.
// RUN: %python %t/mk.py bom %t/openrt-2.0/manifest.json %t/bom/manifest.json
// RUN: env -u INCLUDE -u EXTERNAL_INCLUDE -u LIB -u VCToolsInstallDir -u VCINSTALLDIR \
// RUN:   %clang_cl -ccc-install-dir %t/bom/bin --target=x86_64-pc-windows-msvc \
// RUN:   -fuse-ld=lld -### -- %t/foo.c 2>&1 | FileCheck %s --check-prefix=BOM
// BOM: "-internal-isystem" "{{[^"]*}}{{/|\\\\}}bom{{/|\\\\}}include"
// BOM: "-internal-isystem" "{{[^"]*}}kits{{/|\\\\}}10{{/|\\\\}}Include{{/|\\\\}}10.0.11111.0{{/|\\\\}}um"

// F237: the layout is only used when manifest.json is ours. Not ours: another
// product's above a copied compiler, a malformed one, one nested so deep that
// a recursive reader has no stack left; nor a toolchain root with no include and
// no lib, nor tools that are not in "bin". The search goes on to the normal
// detection, here the environment of a developer prompt.
// RUN: mkdir -p %t/foreign/bin %t/malformed/bin %t/deep/bin %t/nodirs/bin
// RUN: cp %t/openrt-1.0/manifest.json %t/nodirs/manifest.json
// RUN: %python %t/mk.py deep %t/deep/manifest.json
// RUN: env -u INCLUDE -u EXTERNAL_INCLUDE -u LIB -u VCINSTALLDIR VCToolsInstallDir=%t/vc \
// RUN:   %clang_cl -ccc-install-dir %t/foreign/bin --target=x86_64-pc-windows-msvc \
// RUN:   -fuse-ld=lld -### -- %t/foo.c 2>&1 | FileCheck %s --check-prefix=NOTOURS
// RUN: env -u INCLUDE -u EXTERNAL_INCLUDE -u LIB -u VCINSTALLDIR VCToolsInstallDir=%t/vc \
// RUN:   %clang_cl -ccc-install-dir %t/malformed/bin --target=x86_64-pc-windows-msvc \
// RUN:   -fuse-ld=lld -### -- %t/foo.c 2>&1 | FileCheck %s --check-prefix=NOTOURS
// RUN: env -u INCLUDE -u EXTERNAL_INCLUDE -u LIB -u VCINSTALLDIR VCToolsInstallDir=%t/vc \
// RUN:   %clang_cl -ccc-install-dir %t/deep/bin --target=x86_64-pc-windows-msvc \
// RUN:   -fuse-ld=lld -### -- %t/foo.c 2>&1 | FileCheck %s --check-prefix=NOTOURS
// RUN: env -u INCLUDE -u EXTERNAL_INCLUDE -u LIB -u VCINSTALLDIR VCToolsInstallDir=%t/vc \
// RUN:   %clang_cl -ccc-install-dir %t/nodirs/bin --target=x86_64-pc-windows-msvc \
// RUN:   -fuse-ld=lld -### -- %t/foo.c 2>&1 | FileCheck %s --check-prefix=NOTOURS
// RUN: env -u INCLUDE -u EXTERNAL_INCLUDE -u LIB -u VCINSTALLDIR VCToolsInstallDir=%t/vc \
// RUN:   %clang_cl -ccc-install-dir %t/openrt-1.0/tools --target=x86_64-pc-windows-msvc \
// RUN:   -fuse-ld=lld -### -- %t/foo.c 2>&1 | FileCheck %s --check-prefix=NOTOURS
// NOTOURS: "-internal-isystem" "{{[^"]*}}{{/|\\\\}}vc{{/|\\\\}}include"
// NOTOURS: "-libpath:{{[^"]*}}{{/|\\\\}}vc{{/|\\\\}}lib{{/|\\\\}}x64"

// Every shape of manifest.json that our trees have is ours: the manager's
// ("product"), and a bare "libmap". (With "toolchain": false the root is not
// the toolset: cl-openrt-libnames.c.)
// RUN: env -u INCLUDE -u EXTERNAL_INCLUDE -u LIB -u VCINSTALLDIR VCToolsInstallDir=%t/vc \
// RUN:   %clang_cl -ccc-install-dir %t/bare/bin --target=x86_64-pc-windows-msvc \
// RUN:   -fuse-ld=lld -### -- %t/foo.c 2>&1 | FileCheck %s --check-prefix=BARE
// BARE: "-internal-isystem" "{{[^"]*}}{{/|\\\\}}bare{{/|\\\\}}include"
// BARE: "-libpath:{{[^"]*}}{{/|\\\\}}bare{{/|\\\\}}lib{{/|\\\\}}x64"

//--- openrt-1.0/manifest.json
{"product": "openrt", "version": "1.0"}
//--- openrt-1.0/bin/.keep
//--- openrt-1.0/include/stdlib.h
//--- openrt-1.0/lib/x64/.keep
//--- openrt-0.9/bin/.keep
//--- openrt-0.9/include/stdlib.h
//--- openrt-2.0/manifest.json
{"product": "openrt", "version": "2.0", "sdk": {"root": "../kits/10", "version": "10.0.11111.0"}}
//--- openrt-2.0/bin/.keep
//--- openrt-2.0/include/vcruntime.h
//--- kits/10/Include/10.0.11111.0/um/windows.h
//--- kits/10/Include/10.0.22222.0/um/windows.h
//--- otherkits/Include/10.0.33333.0/ucrt/stdlib.h
//--- otherkits/Include/10.0.33333.0/um/windows.h
//--- openrt-1.0/tools/.keep
//--- bom/bin/.keep
//--- bom/include/vcruntime.h
//--- foreign/manifest.json
{"manifest_version": 3, "name": "other", "version": "9.9", "sdk": {"version": "1"}}
//--- foreign/include/stdlib.h
//--- malformed/manifest.json
{"product": "openrt", "version": "3.0", "sdk": {"root":
//--- malformed/include/stdlib.h
//--- deep/include/stdlib.h
//--- bare/manifest.json
{"libmap": "libmap.txt"}
//--- bare/libmap.txt
//--- bare/bin/.keep
//--- bare/include/stdlib.h
//--- mk.py
import sys
if sys.argv[1] == 'bom':
    data = b'\xef\xbb\xbf' + open(sys.argv[2], 'rb').read()
else:
    data = b'{"product": "openrt", "x": ' + b'[' * 200000
open(sys.argv[-1], 'wb').write(data)
//--- vc/include/stdlib.h
//--- foo.c
int main(void) { return 0; }
