// CL-EH-MODEL: /EH and /GX in command line order as cl 19.44 (observed:
// _CPPUNWIND, destructors run during C++ and structured unwinding, extern "C"
// frames, C4530, C4297; x64 /Od and /O2). Classes:
//   OFF  no C++ exceptions: handlers without unwinding (-fms-eh-no-unwind, C4530)
//   S    /EHs code, _CPPUNWIND        SN  /EHs code, no _CPPUNWIND
//   SC   /EHs code + extern "C" nounwind, SNC the same without _CPPUNWIND
//   A    /EHa code, _CPPUNWIND        AN  /EHa code, no _CPPUNWIND
// Lines marked "cl crashes": cl.exe 19.44 itself fails (0xC0000005) when an
// /EH or /GX- changes what a /GX set; here /GX is /EHsc at its place.

// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHc -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHc- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHr -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHr- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHsc -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs-c- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHac -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHsa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHas -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs-a -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa-s -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHsa- -### -- %s 2>&1 | FileCheck --check-prefix=SN %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHas- -### -- %s 2>&1 | FileCheck --check-prefix=AN %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHsc- -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs-c -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHcs -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHc-s -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHscr -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa-c -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs-a- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=SN %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /EHc -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /EHc- -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /EHr -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /EHsc -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /EHs-c- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /GX -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /EHs -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /EHc -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /EHc- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /EHr -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /EHsc -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /EHs-c- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /GX -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /EHs -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=AN %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /EHc -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /EHc- -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /EHr -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /EHsc -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /EHs-c- -### -- %s 2>&1 | FileCheck --check-prefix=AN %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /GX -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /EHs -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /EHc -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /EHc- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /EHr -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /EHsc -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /EHs-c- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /GX -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHc /EHs -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHc /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHc /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHc /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHc /EHc- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHc /EHr -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHc /EHsc -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHc /EHs-c- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHc /GX -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHc /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHc- /EHs -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHc- /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHc- /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHc- /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHc- /EHc -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHc- /EHr -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHc- /EHsc -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHc- /EHs-c- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHc- /GX -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHc- /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHr /EHs -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHr /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHr /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHr /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHr /EHc -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHr /EHc- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHr /EHsc -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHr /EHs-c- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHr /GX -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHr /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHsc /EHs -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHsc /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHsc /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHsc /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=SNC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHsc /EHc -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHsc /EHc- -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHsc /EHr -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHsc /EHs-c- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHsc /GX -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHsc /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs-c- /EHs -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs-c- /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs-c- /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs-c- /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs-c- /EHc -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs-c- /EHc- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs-c- /EHr -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs-c- /EHsc -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs-c- /GX -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs-c- /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /EHs -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=SNC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /EHc -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /EHc- -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /EHr -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /EHsc -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /EHs-c- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /EHs -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /EHc -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /EHc- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /EHr -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /EHsc -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /EHs-c- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /GX -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /EHs /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /EHs /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /EHs /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=SN %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /EHs /GX -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /EHs /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /EHs- /EHs -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /EHs- /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /EHs- /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /EHs- /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /EHs- /GX -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /EHs- /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /EHa /EHs -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /EHa /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=AN %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /EHa /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /EHa /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /EHa /GX -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /EHa /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /EHa- /EHs -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /EHa- /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /EHa- /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /EHa- /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=SN %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /EHa- /GX -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /EHa- /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /GX /EHs -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /GX /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /GX /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /GX /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=SNC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /GX /GX -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /GX /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /GX- /EHs -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /GX- /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /GX- /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /GX- /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /GX- /GX -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs /GX- /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /EHs /EHs -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /EHs /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /EHs /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /EHs /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=SN %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /EHs /GX -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /EHs /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /EHs- /EHs -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /EHs- /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /EHs- /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /EHs- /GX -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /EHs- /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /EHa /EHs -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /EHa /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=AN %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /EHa /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /EHa /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /EHa /GX -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /EHa /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /EHa- /EHs -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /EHa- /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /EHa- /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /EHa- /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /EHa- /GX -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /EHa- /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /GX /EHs -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /GX /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /GX /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /GX /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /GX /GX -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /GX /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /GX- /EHs -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /GX- /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /GX- /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /GX- /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /GX- /GX -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHs- /GX- /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /EHs /EHs -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /EHs /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /EHs /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /EHs /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=SN %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /EHs /GX -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /EHs /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /EHs- /EHs -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /EHs- /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=AN %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /EHs- /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /EHs- /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /EHs- /GX -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /EHs- /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /EHa /EHs -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /EHa /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=AN %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /EHa /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /EHa /GX -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /EHa /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /EHa- /EHs -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /EHa- /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /EHa- /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /EHa- /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /EHa- /GX -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /EHa- /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /GX /EHs -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /GX /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /GX /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /GX /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=SNC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /GX /GX -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /GX /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /GX- /EHs -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /GX- /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /GX- /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /GX- /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /GX- /GX -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa /GX- /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /EHs /EHs -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /EHs /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /EHs /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /EHs /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=SN %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /EHs /GX -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /EHs /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /EHs- /EHs -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /EHs- /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /EHs- /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /EHs- /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /EHs- /GX -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /EHs- /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /EHa /EHs -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /EHa /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=AN %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /EHa /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /EHa /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /EHa /GX -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /EHa /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /EHa- /EHs -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /EHa- /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /EHa- /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /EHa- /GX -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /EHa- /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /GX /EHs -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /GX /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /GX /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /GX /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=SNC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /GX /GX -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /GX /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /GX- /EHs -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /GX- /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /GX- /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /GX- /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /GX- /GX -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /EHa- /GX- /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /EHs /EHs -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /EHs /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /EHs /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /EHs /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=SNC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /EHs /GX -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /EHs /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /EHs- /EHs -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /EHs- /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /EHs- /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /EHs- /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /EHs- /GX -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /EHs- /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /EHa /EHs -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /EHa /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=AN %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /EHa /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /EHa /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /EHa /GX -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /EHa /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /EHa- /EHs -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /EHa- /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /EHa- /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /EHa- /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=SNC %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /EHa- /GX -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /EHa- /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /GX /EHs -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /GX /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /GX /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /GX /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=SNC %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /GX /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /GX- /EHs -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /GX- /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /GX- /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /GX- /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /GX- /GX -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX /GX- /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /EHs /EHs -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /EHs /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /EHs /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /EHs /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=SN %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /EHs /GX -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /EHs /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /EHs- /EHs -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /EHs- /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /EHs- /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /EHs- /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /EHs- /GX -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /EHs- /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /EHa /EHs -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /EHa /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=AN %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /EHa /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /EHa /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /EHa /GX -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /EHa /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /EHa- /EHs -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /EHa- /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /EHa- /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /EHa- /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /EHa- /GX -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /EHa- /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /GX /EHs -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /GX /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /GX /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /GX /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=SNC %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /GX /GX -### -- %s 2>&1 | FileCheck --check-prefix=SC %s
// cl crashes:
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /GX /GX- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /GX- /EHs -### -- %s 2>&1 | FileCheck --check-prefix=S %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /GX- /EHs- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /GX- /EHa -### -- %s 2>&1 | FileCheck --check-prefix=A %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /GX- /EHa- -### -- %s 2>&1 | FileCheck --check-prefix=OFF %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /GX- /GX- /GX -### -- %s 2>&1 | FileCheck --check-prefix=SC %s

// OFF-NOT: "-fcxx-exceptions"
// OFF: "-fms-eh-no-unwind"
// OFF-NOT: "-fexternc-nounwind"
// S: "-fcxx-exceptions" "-fexceptions"
// S-NOT: "-fasync-exceptions"
// S-NOT: "-U_CPPUNWIND"
// S-NOT: "-fexternc-nounwind"
// SN: "-fcxx-exceptions" "-fexceptions" "-U_CPPUNWIND"
// SN-NOT: "-fexternc-nounwind"
// SC: "-fcxx-exceptions" "-fexceptions"
// SC-NOT: "-fasync-exceptions"
// SC-NOT: "-U_CPPUNWIND"
// SC: "-fexternc-nounwind"
// SNC: "-fcxx-exceptions" "-fexceptions" "-U_CPPUNWIND"
// SNC: "-fexternc-nounwind"
// A: "-fcxx-exceptions" "-fexceptions" "-fasync-exceptions"
// A-NOT: "-U_CPPUNWIND"
// A-NOT: "-fexternc-nounwind"
// AN: "-fcxx-exceptions" "-fexceptions" "-fasync-exceptions" "-U_CPPUNWIND"
// AN-NOT: "-fexternc-nounwind"
