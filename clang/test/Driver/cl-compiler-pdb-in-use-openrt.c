// CL-COMPILER-PDB: a PDB that another process holds open does not fail the
// compile; a read-only one does, as with cl.
// REQUIRES: system-windows, x86-registered-target

// RUN: rm -rf %t && split-file %s %t && cd %t && mkdir dir
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Zi /Fddir\ -- a.c
// RUN: ls dir/vc140.pdb
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Zi /Fdx.pdb -- a.c
// RUN: cp x.pdb saved.pdb
// RUN: %python held.py %clang_cl --target=x86_64-pc-windows-msvc /c /Zi /Fdx.pdb -- a.c
// RUN: cmp x.pdb saved.pdb
// RUN: %python -c "import os; os.chmod('x.pdb', 0o444)"
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /Zi /Fdx.pdb -- a.c 2>&1 | FileCheck %s
// RUN: %python -c "import os; os.chmod('x.pdb', 0o666)"
// CHECK: a.c: fatal error C1041: cannot open program database '{{.+}}\x.pdb'

//--- a.c
int a(void) { return 1; }
//--- held.py
import ctypes, subprocess, sys
from ctypes import wintypes
k = ctypes.WinDLL('kernel32', use_last_error=True)
k.CreateFileW.restype = wintypes.HANDLE
k.CreateFileW.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD,
                          wintypes.LPVOID, wintypes.DWORD, wintypes.DWORD,
                          wintypes.HANDLE]
# GENERIC_READ, no sharing, OPEN_EXISTING.
h = k.CreateFileW('x.pdb', 0x80000000, 0, None, 3, 0, None)
assert h != wintypes.HANDLE(-1).value, ctypes.get_last_error()
sys.exit(subprocess.call(sys.argv[1:]))
