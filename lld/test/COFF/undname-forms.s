# REQUIRES: x86
## Decorated names as link.exe 14.51 undecorates them (probed): spaces around
## '*' and '&', the variable's own qualifiers, conversion operators without a
## return type, thunks, separators without a space, dynamic initializers, guards,
## string literals.
# RUN: rm -rf %t.dir && split-file %s %t.dir && cd %t.dir
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc n.s -o n.obj
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1120 -- lld-link /nologo /nodefaultlib /entry:main /subsystem:console n.obj \
# RUN:   | FileCheck --check-prefix=C1 %s
# C1:      {{^}}n.obj : error LNK2019: unresolved external symbol "void (__cdecl** __cdecl f(void))(void)" (?f@@YAPEAP6AXXZXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "void (__cdecl*& __cdecl f(void))(void)" (?f@@YAAEAP6AXXZXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "void (__cdecl&__cdecl f(void))(void)" (?f@@YAA6AXXZXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "void (__cdecl*__cdecl f(void))(void)" (?f@@YAP6AXXZXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "void (__cdecl*__cdecl f(void))(void)" (?f@@YAQ6AXXZXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "void (__cdecl S::*__cdecl f(void))(void)" (?f@@YAP8S@@EAAXXZXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "void __cdecl f(void (__cdecl*const)(void))" (?f@@YAXQ6AXXZ@Z) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "void __cdecl f(void (__cdecl**)(void))" (?f@@YAXPEAP6AXXZ@Z) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "void __cdecl f(void (__cdecl S::**)(void))" (?f@@YAXPEAP8S@@EAAXXZ@Z) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "void __cdecl f(void (__cdecl*(__cdecl*)(int))(void))" (?f@@YAXP6AP6AXXZH@Z@Z) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "void __cdecl f(int * *)" (?f@@YAXPEAPEAH@Z) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "void __cdecl f(int (*)[2])" (?f@@YAXPEAY01H@Z) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "int * x" (?x@@3PEAHEA) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "int const * x" (?x@@3PEBHEA) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "int const * x" (?x@@3QEBHEA) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "int const * const x" (?x@@3PEBHEB) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "int volatile * volatile x" (?x@@3PECHEC) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "int * * x" (?x@@3PEAPEAHEA) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "char const * const * const x" (?x@@3PEBQEBDEB) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "void (__cdecl* x)(void)" (?x@@3P6AXXZEA) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "void (__cdecl*const x)(void)" (?x@@3P6AXXZEB) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "void (__cdecl*volatile x)(void)" (?x@@3P6AXXZC) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "void (__cdecl*const volatile x)(void)" (?x@@3P6AXXZED) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "void (__cdecl&const x)(void)" (?x@@3A6AXXZB) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "void (__cdecl S::* x)(void)" (?x@@3P8S@@EAAXXZEQ1@) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "int S::* x" (?x@@3PEQS@@HEQ1@) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "int (* x)[2]" (?x@@3PEAY01HEA) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "int const & const x" (?x@@3AEBHEB) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "int (& x)[2]" (?x@@3AEAY01HEA) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "int * __restrict __restrict x" (?x@@3PEIAHEIA) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "int __unaligned * __unaligned x" (?x@@3PEFAHEFA) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "class T<int const > x" (?x@@3V?$T@$$CBH@@A) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "public: static int * C::x" (?x@C@@2PEAHEA) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "int const x" (?x@@3HB) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "public: __cdecl C::operator char const *(void)const " (??BC@@QEBAPEBDXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "public: virtual __cdecl C::operator bool(void)const " (??BC@@UEBA_NXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "public: __cdecl C::operator void (__cdecl*)(void)(void)" (??BC@@QEAAP6AXXZXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "public: __cdecl C::operator<int> int const (void)const " (??$?BH@C@@QEBA?BHXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "public: __cdecl C::operator int * const(void)" (??BC@@QEAAQEAHXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "public: __cdecl C::operator bool(void)const & " (??BC@@QEGBA_NXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "void __cdecl f<int [0]>(void)" (??$f@$$BY0A@H@@YAXXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "void __cdecl f<char const [2]>(void)" (??$f@$$BY01$$CBD@@YAXXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "void __cdecl f<int const ,char const >(void)" (??$f@$$CBH$$CBD@@YAXXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "void __cdecl f<class C const >(void)" (??$f@$$CBVC@@@@YAXXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "void __cdecl f<int * const >(void)" (??$f@$$CBPEAH@@YAXXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "void __cdecl f<{public: void __cdecl C::g(void),0}>(void)" (??$f@$H?g@C@@QEAAXXZA@@@YAXXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "void __cdecl f<&int * x>(void)" (??$f@$1?x@@3PEAHEA@@YAXXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "[thunk]:public: virtual void __cdecl C::f`adjustor{8}' (void)" (?f@C@@W7EAAXXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "[thunk]:private: virtual void __cdecl C::f`adjustor{8}' (void)" (?f@C@@G7EAAXXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "[thunk]:protected: virtual void __cdecl C::f`adjustor{8}' (void)" (?f@C@@O7EAAXXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "[thunk]:public: virtual int __cdecl C::f`vtordisp{4294967292,8}' (int)const " (?f@C@@$4PPPPPPPM@7EBAHH@Z) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "[thunk]:public: virtual void __cdecl C::f`vtordispex{8,8,4294967292,8}' (void)" (?f@C@@$R477PPPPPPPM@7EAAXXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "[thunk]: __cdecl C::`vcall'{8,{flat}}' }'" (??_9C@@$B7AA) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "C::`RTTI Base Class Descriptor at (0,-1,0,64)'" (??_R1A@?0A@EA@C@@8) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "class C * `RTTI Type Descriptor'" (??_R0PEAVC@@@8) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "void (__cdecl*)(void) `RTTI Type Descriptor'" (??_R0P6AXXZ@8) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "`string'" (??_C@_0BA@AAAAAAAA@abcdefghijklmno?$AA@) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "void __cdecl `dynamic initializer for 'public: static int C::x''(void)" (??__E?x@C@@2HA@@YAXXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "void __cdecl `dynamic atexit destructor for 'int `void __cdecl f(void)'::`2'::x''(void)" (??__F?x@?1??f@@YAXXZ@4HA@@YAXXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "void __cdecl N::`dynamic initializer for 'x''(void)" (??__Ex@N@@YAXXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "void __cdecl `void __cdecl f(void)'::`2'::`dynamic atexit destructor for 'x''(void)" (??__Fx@?1??f@@YAXXZ@YAXXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "double __cdecl operator "" _km(long double)" (??__K_km@@YANO@Z) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "void __cdecl operator "" _x<int>(void)" (??$?__K_x@H@@YAXXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "`void __cdecl f(void)'::`2'::`local static guard'{2}'" (??_B?1??f@@YAXXZ@51) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "unsigned int `void __cdecl f(void)'::`2'::`local static guard'" (??_B?1??f@@YAXXZ@4IA) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "`void __cdecl f(void)'::`2'::`local static thread guard'{2}'" (??__J?1??f@@YAXXZ@51) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "public: void __cdecl C::f(void) __restrict" (?f@C@@QEIAAXXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "public: void __cdecl C::f(void)const __restrict" (?f@C@@QEIBAXXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "public: int __cdecl C::f(void)const & " (?f@C@@QEGBAHXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "public: int __cdecl C::f(void)const && " (?f@C@@QEHBAHXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "class std::basic_ostream<char,struct std::char_traits<char> > & __cdecl std::operator<<<struct std::char_traits<char> >(class std::basic_ostream<char,struct std::char_traits<char> > &,char const *)" (??$?6U?$char_traits@D@std@@@std@@YAAEAV?$basic_ostream@DU?$char_traits@D@std@@@0@AEAV10@PEBD@Z) referenced in function main{{$}}
# C1-NEXT: {{^}}n.obj : error LNK2019: unresolved external symbol "int * x<int>" (??$x@H@@3PEAHEA) referenced in function main{{$}}
# C1-NEXT: {{^}}n.exe : fatal error LNK1120: 72 unresolved externals{{$}}
# C1-NOT: {{.}}

## A name that cannot be undecorated is shown twice.
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc b.s -o b.obj
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1120 -- lld-link /nologo /nodefaultlib /entry:main /subsystem:console b.obj \
# RUN:   | FileCheck --check-prefix=C2 %s
# C2:      {{^}}b.obj : error LNK2019: unresolved external symbol "??$f@$ML@@@YAXXZ" (??$f@$ML@@@YAXXZ) referenced in function main{{$}}
# C2-NEXT: {{^}}b.obj : error LNK2019: unresolved external symbol "?f@@YAXK@@Z" (?f@@YAXK@@Z) referenced in function main{{$}}
# C2-NEXT: {{^}}b.obj : error LNK2019: unresolved external symbol "?f@@YA$Z" (?f@@YA$Z) referenced in function main{{$}}
# C2-NEXT: {{^}}b.obj : error LNK2019: unresolved external symbol "?@@YAXXZ" (?@@YAXXZ) referenced in function main{{$}}
# C2-NEXT: {{^}}b.exe : fatal error LNK1120: 4 unresolved externals{{$}}
# C2-NOT: {{.}}

#--- n.s
.text
.def main; .scl 2; .type 32; .endef
.globl main
main:
  call "?f@@YAPEAP6AXXZXZ"
  call "?f@@YAAEAP6AXXZXZ"
  call "?f@@YAA6AXXZXZ"
  call "?f@@YAP6AXXZXZ"
  call "?f@@YAQ6AXXZXZ"
  call "?f@@YAP8S@@EAAXXZXZ"
  call "?f@@YAXQ6AXXZ@Z"
  call "?f@@YAXPEAP6AXXZ@Z"
  call "?f@@YAXPEAP8S@@EAAXXZ@Z"
  call "?f@@YAXP6AP6AXXZH@Z@Z"
  call "?f@@YAXPEAPEAH@Z"
  call "?f@@YAXPEAY01H@Z"
  call "?x@@3PEAHEA"
  call "?x@@3PEBHEA"
  call "?x@@3QEBHEA"
  call "?x@@3PEBHEB"
  call "?x@@3PECHEC"
  call "?x@@3PEAPEAHEA"
  call "?x@@3PEBQEBDEB"
  call "?x@@3P6AXXZEA"
  call "?x@@3P6AXXZEB"
  call "?x@@3P6AXXZC"
  call "?x@@3P6AXXZED"
  call "?x@@3A6AXXZB"
  call "?x@@3P8S@@EAAXXZEQ1@"
  call "?x@@3PEQS@@HEQ1@"
  call "?x@@3PEAY01HEA"
  call "?x@@3AEBHEB"
  call "?x@@3AEAY01HEA"
  call "?x@@3PEIAHEIA"
  call "?x@@3PEFAHEFA"
  call "?x@@3V?$T@$$CBH@@A"
  call "?x@C@@2PEAHEA"
  call "?x@@3HB"
  call "??BC@@QEBAPEBDXZ"
  call "??BC@@UEBA_NXZ"
  call "??BC@@QEAAP6AXXZXZ"
  call "??$?BH@C@@QEBA?BHXZ"
  call "??BC@@QEAAQEAHXZ"
  call "??BC@@QEGBA_NXZ"
  call "??$f@$$BY0A@H@@YAXXZ"
  call "??$f@$$BY01$$CBD@@YAXXZ"
  call "??$f@$$CBH$$CBD@@YAXXZ"
  call "??$f@$$CBVC@@@@YAXXZ"
  call "??$f@$$CBPEAH@@YAXXZ"
  call "??$f@$H?g@C@@QEAAXXZA@@@YAXXZ"
  call "??$f@$1?x@@3PEAHEA@@YAXXZ"
  call "?f@C@@W7EAAXXZ"
  call "?f@C@@G7EAAXXZ"
  call "?f@C@@O7EAAXXZ"
  call "?f@C@@$4PPPPPPPM@7EBAHH@Z"
  call "?f@C@@$R477PPPPPPPM@7EAAXXZ"
  call "??_9C@@$B7AA"
  call "??_R1A@?0A@EA@C@@8"
  call "??_R0PEAVC@@@8"
  call "??_R0P6AXXZ@8"
  call "??_C@_0BA@AAAAAAAA@abcdefghijklmno?$AA@"
  call "??__E?x@C@@2HA@@YAXXZ"
  call "??__F?x@?1??f@@YAXXZ@4HA@@YAXXZ"
  call "??__Ex@N@@YAXXZ"
  call "??__Fx@?1??f@@YAXXZ@YAXXZ"
  call "??__K_km@@YANO@Z"
  call "??$?__K_x@H@@YAXXZ"
  call "??_B?1??f@@YAXXZ@51"
  call "??_B?1??f@@YAXXZ@4IA"
  call "??__J?1??f@@YAXXZ@51"
  call "?f@C@@QEIAAXXZ"
  call "?f@C@@QEIBAXXZ"
  call "?f@C@@QEGBAHXZ"
  call "?f@C@@QEHBAHXZ"
  call "??$?6U?$char_traits@D@std@@@std@@YAAEAV?$basic_ostream@DU?$char_traits@D@std@@@0@AEAV10@PEBD@Z"
  call "??$x@H@@3PEAHEA"
  ret

#--- b.s
.text
.def main; .scl 2; .type 32; .endef
.globl main
main:
  call "??$f@$ML@@@YAXXZ"
  call "?f@@YAXK@@Z"
  call "?f@@YA$Z"
  call "?@@YAXXZ"
  ret
