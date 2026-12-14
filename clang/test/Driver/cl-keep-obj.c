// CL-KEEP-OBJ: cl 19.51 compile + link (no /c) keeps every object it hands to
// the linker: <source stem>.obj in the current directory, also for a source in
// another directory, with /Fe, /GL and several sources; /Fo<dir>\ puts it
// there. clang-cl used to compile into temporary files and delete them.

// RUN: rm -rf %t && mkdir -p %t/sub %t/od
// RUN: echo 'int g(void) { return 0; }' > %t/sub/s.c

// RUN: %clang_cl --target=x86_64-pc-windows-msvc -fuse-ld=lld -### -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=ONE %s
// ONE: "-cc1"
// ONE-SAME: "-o" "cl-keep-obj.obj"
// ONE: "-out:cl-keep-obj.exe"
// ONE-SAME: "cl-keep-obj.obj"

// RUN: %clang_cl --target=x86_64-pc-windows-msvc -fuse-ld=lld -### /Fefoo -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=FE %s
// FE: "-cc1"
// FE-SAME: "-o" "cl-keep-obj.obj"
// FE: "-out:foo.exe"
// FE-SAME: "cl-keep-obj.obj"

// RUN: %clang_cl --target=x86_64-pc-windows-msvc -fuse-ld=lld -### /GL -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=GL %s
// GL: "-cc1"
// GL-SAME: "-o" "cl-keep-obj.obj"
// GL: "-out:cl-keep-obj.exe"
// GL-SAME: "cl-keep-obj.obj"

// Two sources, one in a subdirectory: both objects in the current directory.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -fuse-ld=lld -### -- %s %t/sub/s.c 2>&1 \
// RUN:   | FileCheck --check-prefix=TWO %s
// TWO: "-cc1"
// TWO-SAME: "-o" "cl-keep-obj.obj"
// TWO: "-cc1"
// TWO-SAME: "-o" "s.obj"
// TWO: "-out:cl-keep-obj.exe"
// TWO-SAME: "cl-keep-obj.obj" "s.obj"

// /Fo<dir>\ as before.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc -fuse-ld=lld -### /Fo%t/od/ -- %s 2>&1 \
// RUN:   | FileCheck --check-prefix=FODIR %s
// FODIR: "-cc1"
// FODIR-SAME: "-o" "{{.*}}od{{[/\\]+}}cl-keep-obj.obj"

int main(void) { return 0; }
