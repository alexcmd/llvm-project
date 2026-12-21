// DEVMAP-FOREIGN (p0317 r8): a dev install's libmap is keyed by the openrt
// default-lib name and gives the name on %LIB% (openruntime_md -> msvcrt).
// Those names hold with any toolset: also when the command line names another
// toolset with /vctoolsdir (the runtime's sysroot build names the sysroot it
// builds), where a payload's map (cl-openrt-cfg-toolset.c) is read backwards.
// Before the fix the foreign case recorded openruntime_md (LNK1181).

// REQUIRES: x86-registered-target

// RUN: rm -rf %t && split-file %s %t
// RUN: mkdir -p %t/dev/bin %t/sysroot/include

// The dev install alone: the map's %LIB% names.
// RUN: env -u INCLUDE -u EXTERNAL_INCLUDE -u LIB -u VCToolsInstallDir -u VCINSTALLDIR \
// RUN:   %clang_cl -ccc-install-dir %t/dev/bin --target=x86_64-pc-windows-msvc \
// RUN:   /vctoolsdir %t/dev /MD -### -- %t/foo.c 2>&1 | FileCheck %s --check-prefix=MD

// Another toolset named by /vctoolsdir (foreign): still the map's %LIB% names.
// RUN: env -u INCLUDE -u EXTERNAL_INCLUDE -u LIB -u VCToolsInstallDir -u VCINSTALLDIR \
// RUN:   %clang_cl -ccc-install-dir %t/dev/bin --target=x86_64-pc-windows-msvc \
// RUN:   /vctoolsdir %t/sysroot /MD -### -- %t/foo.c 2>&1 | FileCheck %s --check-prefixes=MD,FOREIGN
// RUN: env -u INCLUDE -u EXTERNAL_INCLUDE -u LIB -u VCToolsInstallDir -u VCINSTALLDIR \
// RUN:   %clang_cl -ccc-install-dir %t/dev/bin --target=x86_64-pc-windows-msvc \
// RUN:   /vctoolsdir %t/sysroot /MTd -### -- %t/foo.c 2>&1 | FileCheck %s --check-prefix=MTD

// MD: "--dependent-lib=msvcrt" "--dependent-lib=oldnames"
// MD-NOT: openruntime_md
// FOREIGN: "-noopenrtlibmap"
// MTD: "--dependent-lib=libcmtd" "--dependent-lib=oldnames"
// MTD-NOT: openruntime_mtd

//--- dev/manifest.json
{"toolchain":false,"libmap":"lib/openrt-libmap.txt"}
//--- dev/lib/openrt-libmap.txt
# dev install: openrt default-lib name -> library name on %LIB%
openruntime_md	msvcrt
openruntime_mdd	msvcrtd
openruntime_mt	libcmt
openruntime_mtd	libcmtd
openoldnames	oldnames
//--- dev/include/.keep
//--- foo.c
int main(void) { return 0; }