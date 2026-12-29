# REQUIRES: x86
# RUN: llvm-mc -triple=x86_64-windows-msvc -filetype=obj -o %t.obj %s

# All references to a single undefined symbol count as a single error -- but
# at most 10 references are printed.
# RUN: echo ".globl bar" > %t.moreref.s
# RUN: echo "bar:" >> %t.moreref.s
# RUN: echo '  call "?foo@@YAHXZ"' >> %t.moreref.s
# RUN: echo '  call "?foo@@YAHXZ"' >> %t.moreref.s
# RUN: echo '  call "?foo@@YAHXZ"' >> %t.moreref.s
# RUN: echo '  call "?foo@@YAHXZ"' >> %t.moreref.s
# RUN: echo '  call "?foo@@YAHXZ"' >> %t.moreref.s
# RUN: echo '  call "?foo@@YAHXZ"' >> %t.moreref.s
# RUN: echo '  call "?foo@@YAHXZ"' >> %t.moreref.s
# RUN: echo '  call "?foo@@YAHXZ"' >> %t.moreref.s
# RUN: echo '  call "?foo@@YAHXZ"' >> %t.moreref.s
# RUN: echo '  call "?foo@@YAHXZ"' >> %t.moreref.s
# RUN: llvm-mc -triple=x86_64-windows-msvc -filetype=obj -o %t2.obj %t.moreref.s
# RUN: llvm-as %S/Inputs/undefined-symbol-multi-lto.ll -o %t3.obj
# RUN: env LLD_IN_TEST=1 not lld-link /out:/dev/null  %t.obj %t2.obj %t3.obj 2>&1 | FileCheck --check-prefix=LNK %s
# RUN: env LLD_IN_TEST=1 not lld-link -lldmingw /out:/dev/null  %t.obj %t2.obj %t3.obj 2>&1 | FileCheck %s

# link.exe 14.51 (measured): one line per referencing file, objects before bitcode, the
# hint of a defined symbol of the same source name after a symbol's last line, the
# inferred entry point last; all checked before LTO.
# LNK:      {{.*}}tmp.obj : error LNK2001: unresolved external symbol "int __cdecl foo(void)" (?foo@@YAHXZ)
# LNK-NEXT: {{.*}}tmp2.obj : error LNK2001: unresolved external symbol "int __cdecl foo(void)" (?foo@@YAHXZ)
# LNK-NEXT: {{.*}}tmp3.obj : error LNK2001: unresolved external symbol "int __cdecl foo(void)" (?foo@@YAHXZ)
# LNK-NEXT: {{.*}}tmp.obj : error LNK2001: unresolved external symbol "int __cdecl bar(void)" (?bar@@YAHXZ)
# LNK-NEXT: {{.*}}tmp3.obj : error LNK2001: unresolved external symbol "int __cdecl bar(void)" (?bar@@YAHXZ)
# LNK-NEXT: {{^}}  Hint on symbols that are defined and could potentially match:{{$}}
# LNK-NEXT: {{^}}    bar{{$}}
# LNK-NEXT: {{^}}LINK : error LNK2001: unresolved external symbol mainCRTStartup{{$}}
# LNK-NEXT: {{.+}} : fatal error LNK1120: 3 unresolved externals

# MinGW mode keeps lld's own report.
# CHECK: error: undefined symbol: int __cdecl foo(void)
# CHECK-NEXT: >>> referenced by {{.*}}tmp.obj:(main)
# CHECK-NEXT: >>> referenced by {{.*}}tmp.obj:(main)
# CHECK-NEXT: >>> referenced by {{.*}}tmp2.obj:(bar)
# CHECK-NEXT: >>> referenced 10 more times
# CHECK-EMPTY:
# CHECK-NEXT: error: undefined symbol: int __cdecl bar(void)
# CHECK-NEXT: >>> referenced by {{.*}}.obj:(main)
# CHECK-NEXT: >>> referenced by {{.*}}.obj:(f1)
# CHECK-NEXT: >>> referenced by {{.*}}undefined-symbol-multi-lto.ll
# CHECK-NEXT: >>>               {{.*}}tmp3.obj

        .section        .text,"xr",one_only,main
.globl main
main:
	call	"?foo@@YAHXZ"
	call	"?foo@@YAHXZ"
	call	"?bar@@YAHXZ"

f1:
	call	"?bar@@YAHXZ"
.Lfunc_end1:
