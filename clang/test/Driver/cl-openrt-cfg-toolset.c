// CFG-TOOLSET-DEFAULTS / FOREIGN-TOOLSET (F227): an openrt install's
// clang-cl.cfg pins the install as the VC toolset (/vctoolsdir <root>) and the
// Windows SDK (/winsdkdir, /winsdkversion); the driver derives the include
// dirs from them, after the overlay's virtual dir. These are defaults: a VC
// toolset on the command line (/vctoolsdir, /winsysroot) replaces the cfg's
// VC options, an SDK there (/winsdkdir, /winsysroot) the cfg's SDK options.
// A toolset other than the install is used as given: no header overlay (it
// would shadow that toolset's headers of the same names), the default-lib
// names read backwards through the libmap (that toolset's own names) and
// lld-link told not to map them (-noopenrtlibmap). %INCLUDE% stays unused
// (the cfg names a toolset). /X drops every standard dir but the overlay's;
// a user /imsvc dir comes before the cfg's toolset.

// REQUIRES: x86-registered-target

// RUN: rm -rf %t && split-file %s %t
// RUN: mkdir -p %t/inst/bin %t/vc/include %t/my
// RUN: sed -e 's|ROOT|%/t|g' %t/cfg.in > %t/inst/bin/inst.cfg
// RUN: sed -e 's|VROOT|%/t/virt/include|g' %t/m.json > %t/inst/manifest.json
// RUN: sed -e 's|VROOT|%/t/virt/include|g' %t/names.yaml > %t/inst/include/openrt-names.yaml

// The cfg alone: overlay, install, SDK of the cfg; openrt names, libmap on.
// RUN: env -u INCLUDE -u EXTERNAL_INCLUDE -u LIB -u VCToolsInstallDir -u VCINSTALLDIR \
// RUN:   %clang_cl -ccc-install-dir %t/inst/bin --config=%t/inst/bin/inst.cfg \
// RUN:   --target=x86_64-pc-windows-msvc /MD -### -- %t/foo.c 2>&1 \
// RUN:   | FileCheck %s --check-prefixes=OVL,OWN,INST,SDK1 --implicit-check-not=-noopenrtlibmap

// /vctoolsdir naming the install itself is not foreign.
// RUN: env -u INCLUDE -u EXTERNAL_INCLUDE -u LIB -u VCToolsInstallDir -u VCINSTALLDIR \
// RUN:   %clang_cl -ccc-install-dir %t/inst/bin --config=%t/inst/bin/inst.cfg \
// RUN:   --target=x86_64-pc-windows-msvc /MD /vctoolsdir %t/inst/ -### -- %t/foo.c 2>&1 \
// RUN:   | FileCheck %s --check-prefixes=OVL,OWN,INST,SDK1 --implicit-check-not=-noopenrtlibmap

// /vctoolsdir of another toolset: its headers, the cfg's SDK, its lib names.
// RUN: env -u INCLUDE -u EXTERNAL_INCLUDE -u LIB -u VCToolsInstallDir -u VCINSTALLDIR \
// RUN:   %clang_cl -ccc-install-dir %t/inst/bin --config=%t/inst/bin/inst.cfg \
// RUN:   --target=x86_64-pc-windows-msvc /MD /vctoolsdir %t/vc -### -- %t/foo.c 2>&1 \
// RUN:   | FileCheck %s --check-prefixes=FOREIGN,VC,SDK1 \
// RUN:       --implicit-check-not=-ivfsoverlay --implicit-check-not=openrt-names
// The last /vctoolsdir of the command line wins.
// RUN: env -u INCLUDE -u EXTERNAL_INCLUDE -u LIB -u VCToolsInstallDir -u VCINSTALLDIR \
// RUN:   %clang_cl -ccc-install-dir %t/inst/bin --config=%t/inst/bin/inst.cfg \
// RUN:   --target=x86_64-pc-windows-msvc /MD /vctoolsdir %t/inst /vctoolsdir %t/vc \
// RUN:   -### -- %t/foo.c 2>&1 | FileCheck %s --check-prefixes=FOREIGN,VC,SDK1 \
// RUN:       --implicit-check-not=-ivfsoverlay --implicit-check-not=openrt-names

// /winsysroot: VC and SDK from the sysroot, nothing of the cfg's toolset.
// RUN: env -u INCLUDE -u EXTERNAL_INCLUDE -u LIB -u VCToolsInstallDir -u VCINSTALLDIR \
// RUN:   %clang_cl -ccc-install-dir %t/inst/bin --config=%t/inst/bin/inst.cfg \
// RUN:   --target=x86_64-pc-windows-msvc /MD /winsysroot %t/sr -### -- %t/foo.c 2>&1 \
// RUN:   | FileCheck %s --check-prefixes=FOREIGN,SR \
// RUN:       --implicit-check-not=-ivfsoverlay --implicit-check-not=openrt-names

// /winsdkdir: that SDK at its own newest version (not the cfg's
// /winsdkversion); the VC toolset stays the install.
// RUN: env -u INCLUDE -u EXTERNAL_INCLUDE -u LIB -u VCToolsInstallDir -u VCINSTALLDIR \
// RUN:   %clang_cl -ccc-install-dir %t/inst/bin --config=%t/inst/bin/inst.cfg \
// RUN:   --target=x86_64-pc-windows-msvc /MD /winsdkdir %t/sdk2 -### -- %t/foo.c 2>&1 \
// RUN:   | FileCheck %s --check-prefixes=OVL,OWN,INST,SDK2 --implicit-check-not=-noopenrtlibmap

// %INCLUDE% (a Visual Studio developer shell) stays out: the cfg's toolset.
// RUN: env -u EXTERNAL_INCLUDE -u LIB -u VCToolsInstallDir -u VCINSTALLDIR INCLUDE=%t/vc/include \
// RUN:   %clang_cl -ccc-install-dir %t/inst/bin --config=%t/inst/bin/inst.cfg \
// RUN:   --target=x86_64-pc-windows-msvc /MD -### -- %t/foo.c 2>&1 \
// RUN:   | FileCheck %s --check-prefixes=OVL,OWN,INST,SDK1,NOENV --implicit-check-not=-noopenrtlibmap

// /X: no standard dir but the overlay's.
// RUN: env -u INCLUDE -u EXTERNAL_INCLUDE -u LIB -u VCToolsInstallDir -u VCINSTALLDIR \
// RUN:   %clang_cl -ccc-install-dir %t/inst/bin --config=%t/inst/bin/inst.cfg \
// RUN:   --target=x86_64-pc-windows-msvc /MD /X -### -- %t/foo.c 2>&1 \
// RUN:   | FileCheck %s --check-prefixes=OVL,NOSTD

// A user /imsvc dir is searched before the cfg's toolset.
// RUN: env -u INCLUDE -u EXTERNAL_INCLUDE -u LIB -u VCToolsInstallDir -u VCINSTALLDIR \
// RUN:   %clang_cl -ccc-install-dir %t/inst/bin --config=%t/inst/bin/inst.cfg \
// RUN:   --target=x86_64-pc-windows-msvc /MD /imsvc %t/my -### -- %t/foo.c 2>&1 \
// RUN:   | FileCheck %s --check-prefixes=IMSVC

// Checks in the order of the -### output (compile job, then link job).
// OVL: "-ivfsoverlay"
// OWN: "--dependent-lib=openruntime_md" "--dependent-lib=openoldnames"
// FOREIGN: "--dependent-lib=msvcrt" "--dependent-lib=oldnames"
// IMSVC: "-internal-isystem" "{{[^"]*}}my"
// OVL: "-internal-isystem" "{{[^"]*}}virt{{[/\\]+}}include"
// NOSTD-NOT: inst{{[/\\]+}}include"
// NOSTD-NOT: Include{{[/\\]+}}10.0
// IMSVC: "-internal-isystem" "{{[^"]*}}inst{{[/\\]+}}include"
// INST: "-internal-isystem" "{{[^"]*}}inst{{[/\\]+}}include"
// VC-NOT: inst{{[/\\]+}}include"
// VC: "-internal-isystem" "{{[^"]*}}vc{{[/\\]+}}include"
// VC-NOT: inst{{[/\\]+}}include"
// SR-NOT: inst{{[/\\]+}}include"
// SR: "-internal-isystem" "{{[^"]*}}sr{{[/\\]+}}VC{{[/\\]+}}Tools{{[/\\]+}}MSVC{{[/\\]+}}14.99.1{{[/\\]+}}include"
// SR-NOT: {{[/\\]}}sdk{{[/\\]+}}Include
// SR: "-internal-isystem" "{{[^"]*}}sr{{[/\\]+}}Windows Kits{{[/\\]+}}10{{[/\\]+}}Include{{[/\\]+}}10.0.2.0{{[/\\]+}}ucrt"
// SR-NOT: {{[/\\]}}sdk{{[/\\]+}}Include
// SDK1: "-internal-isystem" "{{[^"]*}}sdk{{[/\\]+}}Include{{[/\\]+}}10.0.1.0{{[/\\]+}}ucrt"
// SDK2: "-internal-isystem" "{{[^"]*}}sdk2{{[/\\]+}}Include{{[/\\]+}}10.0.3.0{{[/\\]+}}ucrt"
// NOENV-NOT: vc{{[/\\]+}}include"
// FOREIGN: "-noopenrtlibmap"

// The header itself: the overlay's name with the cfg alone, the toolset's
// own header of that name with a foreign /vctoolsdir.
// RUN: env -u INCLUDE -u EXTERNAL_INCLUDE -u LIB -u VCToolsInstallDir -u VCINSTALLDIR \
// RUN:   %clang_cl -ccc-install-dir %t/inst/bin --config=%t/inst/bin/inst.cfg \
// RUN:   --target=x86_64-pc-windows-msvc /E -- %t/foo.c 2>&1 | FileCheck %s --check-prefix=PPINST
// PPINST: int from_install;
// RUN: env -u INCLUDE -u EXTERNAL_INCLUDE -u LIB -u VCToolsInstallDir -u VCINSTALLDIR \
// RUN:   %clang_cl -ccc-install-dir %t/inst/bin --config=%t/inst/bin/inst.cfg \
// RUN:   --target=x86_64-pc-windows-msvc /vctoolsdir %t/vc /E -- %t/foo.c 2>&1 \
// RUN:   | FileCheck %s --check-prefix=PPVC
// PPVC: int from_vc_toolset;

//--- cfg.in
-fuse-ld=lld
/vctoolsdir "ROOT/inst"
/winsdkdir "ROOT/sdk"
/winsdkversion 10.0.1.0
//--- m.json
{"toolchain": false, "libmap": "lib/openrt-libmap.txt",
 "overlay": {"file": "include/openrt-names.yaml", "prefix": "VROOT"}}
//--- names.yaml
{ 'version': 0, 'overlay-relative': true,
  'roots': [ { 'name': 'VROOT', 'type': 'directory',
               'contents': [ { 'name': 'vapi.h', 'type': 'file',
                               'external-contents': 'openapi.h' } ] } ] }
//--- inst/lib/openrt-libmap.txt
msvcrt	openruntime_md.lib
oldnames	openoldnames.lib
//--- inst/include/openapi.h
int from_install;
//--- vc/include/vapi.h
int from_vc_toolset;
//--- sdk/Include/10.0.1.0/ucrt/.keep
//--- sdk2/Include/10.0.3.0/ucrt/.keep
//--- sr/VC/Tools/MSVC/14.99.1/include/.keep
//--- sr/Windows Kits/10/Include/10.0.2.0/ucrt/.keep
//--- foo.c
#include <vapi.h>
