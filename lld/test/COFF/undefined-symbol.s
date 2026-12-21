# REQUIRES: x86
# RUN: llvm-mc -triple=x86_64-windows-msvc -filetype=obj -o %t.obj %s
# RUN: env LLD_IN_TEST=1 not lld-link /out:%t.exe %t.obj 2>&1 | FileCheck --check-prefix=LNK %s
# RUN: env LLD_IN_TEST=1 not lld-link /out:%t.exe /demangle %t.obj 2>&1 | FileCheck --check-prefix=LNK %s
# RUN: env LLD_IN_TEST=1 not lld-link /out:%t.exe /demangle:no %t.obj 2>&1 | FileCheck --check-prefix=LNK %s
# RUN: env LLD_IN_TEST=1 not lld-link -lldmingw /out:%t.exe %t.obj 2>&1 | FileCheck %s
# RUN: env LLD_IN_TEST=1 not lld-link -lldmingw /out:%t.exe /demangle:no %t.obj 2>&1 | FileCheck --check-prefix=NODEMANGLE %s

# link.exe 14.51 (probed): one line per symbol and referencing file, the
# symbol undecorated and decorated, LNK2019 naming the function holding the
# first reference, the inferred entry point last, then LNK1120. /DEMANGLE
# changes nothing.
# LNK:      {{.*}}.obj : error LNK2019: unresolved external symbol "int __cdecl foo(void)" (?foo@@YAHXZ) referenced in function main
# LNK-NEXT: {{.*}}.obj : error LNK2019: unresolved external symbol "int __cdecl bar(void)" (?bar@@YAHXZ) referenced in function main
# LNK-NEXT: {{.*}}.obj : error LNK2019: unresolved external symbol "__declspec(dllimport) int __cdecl baz(void)" (__imp_?baz@@YAHXZ) referenced in function f2
# LNK-NEXT: {{.*}}.obj : error LNK2019: unresolved external symbol __imp_undecorated referenced in function f2
# LNK-NEXT: LINK : error LNK2001: unresolved external symbol mainCRTStartup
# LNK-NEXT: {{.*}}.exe : fatal error LNK1120: 5 unresolved externals
# LNK-NOT: undefined symbol

# MinGW mode keeps lld's own report.
# NODEMANGLE: error: undefined symbol: ?foo@@YAHXZ
# NODEMANGLE: error: undefined symbol: ?bar@@YAHXZ
# NODEMANGLE: error: undefined symbol: __imp_?baz@@YAHXZ
# NODEMANGLE: error: undefined symbol: __imp_undecorated

# CHECK: error: undefined symbol: int __cdecl foo(void)
# CHECK-NEXT: >>> referenced by {{.*}}.obj:(main)
# CHECK-NEXT: >>> referenced by {{.*}}.obj:(main)
# CHECK-EMPTY:
# CHECK-NEXT: error: undefined symbol: int __cdecl bar(void)
# CHECK-NEXT: >>> referenced by {{.*}}.obj:(main)
# CHECK-NEXT: >>> referenced by {{.*}}.obj:(f1)
# CHECK-EMPTY:
# CHECK-NEXT: error: undefined symbol: __declspec(dllimport) int __cdecl baz(void)
# CHECK-NEXT: >>> referenced by {{.*}}.obj:(f2)
# CHECK-EMPTY:
# CHECK-NEXT: error: undefined symbol: __declspec(dllimport) undecorated
# CHECK-NEXT: >>> referenced by {{.*}}.obj:(f2)

        .section        .text,"xr",one_only,main
.globl main
        .def main; .scl 2; .type 32; .endef
main:
	call	"?foo@@YAHXZ"
	call	"?foo@@YAHXZ"
	call	"?bar@@YAHXZ"

        .def f1; .scl 3; .type 32; .endef
f1:
	call	"?bar@@YAHXZ"
.Lfunc_end1:

        .section        .text,"xr",one_only,f2
.globl f2
        .def f2; .scl 2; .type 32; .endef
f2:
	callq	*"__imp_?baz@@YAHXZ"(%rip)
	callq	*__imp_undecorated(%rip)
