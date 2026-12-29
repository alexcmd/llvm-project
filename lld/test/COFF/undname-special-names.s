# REQUIRES: x86
## The compiler's special names as link.exe 14.51 undecorates them (probed): each
## abbreviation of LLVM's demangler ("dtor", "ctor", "displacement map") is
## written out. lld-link used to make the long form by search and replace, which
## found "ctor" in its own result "constructor" and grew the text until the
## memory was full. One name per special name, so that none of them can hang.
# RUN: rm -rf %t.dir && split-file %s %t.dir && cd %t.dir
# RUN: llvm-mc -filetype=obj -triple=x86_64-windows-msvc s.s -o s.obj
# RUN: env LLD_IN_TEST=1 %python %p/Inputs/exit-code.py 1120 -- lld-link /nologo /nodefaultlib /entry:main /subsystem:console s.obj \
# RUN:   | FileCheck --check-prefix=C1 %s
# C1:      {{^}}s.obj : error LNK2019: unresolved external symbol "public: void __cdecl C::`vbase destructor'(void)" (??_DC@@QEAAXXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}s.obj : error LNK2019: unresolved external symbol "public: virtual void * __cdecl C::`vector deleting destructor'(unsigned int)" (??_EC@@UEAAPEAXI@Z) referenced in function main{{$}}
# C1-NEXT: {{^}}s.obj : error LNK2019: unresolved external symbol "[thunk]:public: virtual void * __cdecl C::`vector deleting destructor'`adjustor{8}' (unsigned int)" (??_EC@@W7EAAPEAXI@Z) referenced in function main{{$}}
# C1-NEXT: {{^}}s.obj : error LNK2019: unresolved external symbol "void __cdecl `vector deleting destructor'(void)" (??_E@YAXXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}s.obj : error LNK2019: unresolved external symbol "public: void __cdecl C::`default constructor closure'(void)" (??_FC@@QEAAXXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}s.obj : error LNK2019: unresolved external symbol "public: virtual void * __cdecl C::`scalar deleting destructor'(unsigned int)" (??_GC@@UEAAPEAXI@Z) referenced in function main{{$}}
# C1-NEXT: {{^}}s.obj : error LNK2019: unresolved external symbol "public: virtual void * __cdecl N::T<int>::`scalar deleting destructor'(unsigned int)" (??_G?$T@H@N@@UEAAPEAXI@Z) referenced in function main{{$}}
# C1-NEXT: {{^}}s.obj : error LNK2019: unresolved external symbol "void __cdecl `vector constructor iterator'(void *,unsigned __int64,unsigned __int64,void * (__cdecl*)(void *))" (??_H@YAXPEAX_K1P6APEAX0@Z@Z) referenced in function main{{$}}
# C1-NEXT: {{^}}s.obj : error LNK2019: unresolved external symbol "void __cdecl `vector destructor iterator'(void *,unsigned __int64,unsigned __int64,void (__cdecl*)(void *))" (??_I@YAXPEAX_K1P6AX0@Z@Z) referenced in function main{{$}}
# C1-NEXT: {{^}}s.obj : error LNK2019: unresolved external symbol "void __cdecl `vector vbase constructor iterator'(void)" (??_J@YAXXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}s.obj : error LNK2019: unresolved external symbol "void __cdecl `virtual displacement map'(void)" (??_K@YAXXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}s.obj : error LNK2019: unresolved external symbol "void __cdecl `eh vector constructor iterator'(void *,unsigned __int64,unsigned __int64,void (__cdecl*)(void *),void (__cdecl*)(void *))" (??_L@YAXPEAX_K1P6AX0@Z2@Z) referenced in function main{{$}}
# C1-NEXT: {{^}}s.obj : error LNK2019: unresolved external symbol "void __cdecl `eh vector destructor iterator'(void *,unsigned __int64,unsigned __int64,void (__cdecl*)(void *))" (??_M@YAXPEAX_K1P6AX0@Z@Z) referenced in function main{{$}}
# C1-NEXT: {{^}}s.obj : error LNK2019: unresolved external symbol "void __cdecl `eh vector vbase constructor iterator'(void)" (??_N@YAXXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}s.obj : error LNK2019: unresolved external symbol "public: void __cdecl C::`copy constructor closure'(class C &)" (??_OC@@QEAAXAEAV0@@Z) referenced in function main{{$}}
# C1-NEXT: {{^}}s.obj : error LNK2019: unresolved external symbol "public: void __cdecl C::`local vftable constructor closure'(void)" (??_TC@@QEAAXXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}s.obj : error LNK2019: unresolved external symbol "void * __cdecl operator new[](unsigned __int64)" (??_U@YAPEAX_K@Z) referenced in function main{{$}}
# C1-NEXT: {{^}}s.obj : error LNK2019: unresolved external symbol "void __cdecl operator delete[](void *)" (??_V@YAXPEAX@Z) referenced in function main{{$}}
# C1-NEXT: {{^}}s.obj : error LNK2019: unresolved external symbol "void __cdecl `managed vector constructor iterator'(void)" (??__A@YAXXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}s.obj : error LNK2019: unresolved external symbol "void __cdecl `managed vector destructor iterator'(void)" (??__B@YAXXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}s.obj : error LNK2019: unresolved external symbol "void __cdecl `eh vector copy constructor iterator'(void)" (??__C@YAXXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}s.obj : error LNK2019: unresolved external symbol "void __cdecl `eh vector vbase copy constructor iterator'(void)" (??__D@YAXXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}s.obj : error LNK2019: unresolved external symbol "void __cdecl `vector copy constructor iterator'(void)" (??__G@YAXXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}s.obj : error LNK2019: unresolved external symbol "void __cdecl `vector vbase copy constructor iterator'(void)" (??__H@YAXXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}s.obj : error LNK2019: unresolved external symbol "void __cdecl `managed vector copy constructor iterator'(void)" (??__I@YAXXZ) referenced in function main{{$}}
# C1-NEXT: {{^}}s.obj : error LNK2019: unresolved external symbol "const C::`vftable'" (??_7C@@6B@) referenced in function main{{$}}
# C1-NEXT: {{^}}s.obj : error LNK2019: unresolved external symbol "const C::`vbtable'" (??_8C@@7B@) referenced in function main{{$}}
# C1-NEXT: {{^}}s.obj : error LNK2019: unresolved external symbol "class C `RTTI Type Descriptor'" (??_R0?AVC@@@8) referenced in function main{{$}}
# C1-NEXT: {{^}}s.obj : error LNK2019: unresolved external symbol "C::`RTTI Base Class Array'" (??_R2C@@8) referenced in function main{{$}}
# C1-NEXT: {{^}}s.obj : error LNK2019: unresolved external symbol "C::`RTTI Class Hierarchy Descriptor'" (??_R3C@@8) referenced in function main{{$}}
# C1-NEXT: {{^}}s.obj : error LNK2019: unresolved external symbol "const C::`RTTI Complete Object Locator'" (??_R4C@@6B@) referenced in function main{{$}}
# C1-NEXT: {{^}}s.obj : error LNK2019: unresolved external symbol "public: __cdecl ctor::ctor(void)" (??0ctor@@QEAA@XZ) referenced in function main{{$}}
# C1-NEXT: {{^}}s.obj : error LNK2019: unresolved external symbol "public: __cdecl dtor::~dtor(void)" (??1dtor@@QEAA@XZ) referenced in function main{{$}}
# C1-NEXT: {{^}}s.obj : error LNK2019: unresolved external symbol "public: virtual void * __cdecl dtor::`scalar deleting destructor'(unsigned int)" (??_Gdtor@@UEAAPEAXI@Z) referenced in function main{{$}}
# C1-NEXT: {{^}}s.exe : fatal error LNK1120: 34 unresolved externals{{$}}
# C1-NOT: {{.}}

## The other tools share the demangler, not that form; they finish as well.
# RUN: llvm-nm --demangle s.obj | FileCheck --check-prefix=NM %s
# NM: C::`scalar deleting dtor'(unsigned int)

#--- s.s
.text
.def main; .scl 2; .type 32; .endef
.globl main
main:
  call "??_DC@@QEAAXXZ"
  call "??_EC@@UEAAPEAXI@Z"
  call "??_EC@@W7EAAPEAXI@Z"
  call "??_E@YAXXZ"
  call "??_FC@@QEAAXXZ"
  call "??_GC@@UEAAPEAXI@Z"
  call "??_G?$T@H@N@@UEAAPEAXI@Z"
  call "??_H@YAXPEAX_K1P6APEAX0@Z@Z"
  call "??_I@YAXPEAX_K1P6AX0@Z@Z"
  call "??_J@YAXXZ"
  call "??_K@YAXXZ"
  call "??_L@YAXPEAX_K1P6AX0@Z2@Z"
  call "??_M@YAXPEAX_K1P6AX0@Z@Z"
  call "??_N@YAXXZ"
  call "??_OC@@QEAAXAEAV0@@Z"
  call "??_TC@@QEAAXXZ"
  call "??_U@YAPEAX_K@Z"
  call "??_V@YAXPEAX@Z"
  call "??__A@YAXXZ"
  call "??__B@YAXXZ"
  call "??__C@YAXXZ"
  call "??__D@YAXXZ"
  call "??__G@YAXXZ"
  call "??__H@YAXXZ"
  call "??__I@YAXXZ"
  call "??_7C@@6B@"
  call "??_8C@@7B@"
  call "??_R0?AVC@@@8"
  call "??_R2C@@8"
  call "??_R3C@@8"
  call "??_R4C@@6B@"
  call "??0ctor@@QEAA@XZ"
  call "??1dtor@@QEAA@XZ"
  call "??_Gdtor@@UEAAPEAXI@Z"
  ret
