// CL-COMPILER-PDB: /Zi and /ZI write the program database build systems list as
// an output (names, /Zs, failed compile, C1041 observed with cl 19.51). It has
// no types; the objects stay complete.
// REQUIRES: x86-registered-target

// RUN: rm -rf %t && split-file %s %t && cd %t && mkdir dir

/// Names.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Zi -- a.c
// RUN: llvm-pdbutil dump -summary -streams vc140.pdb | FileCheck --check-prefix=PDB %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /ZI /Fdzi -- a.c
// RUN: llvm-pdbutil dump -summary -streams zi.pdb | FileCheck --check-prefix=PDB %s
/// B13 (cl 14.51): /ZI also writes <pdb stem>.idb (contents ours: the same
/// program database without types); /Zi does not.
// RUN: ls zi.idb
// RUN: not ls vc140.idb
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /ZI /Fdidbx.x -- a.c
// RUN: ls idbx.x idbx.idb
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Zi /Fdx.db -- a.c
// RUN: ls x.db
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Zi /Fddir/ -- a.c
// RUN: ls dir/vc140.pdb
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Zi /Fddir -- a.c
// RUN: ls dir.pdb
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Zi /Fd:colon.pdb -- a.c
// RUN: ls colon.pdb
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Zi /Fd: sep.pdb -- a.c
// RUN: ls sep.pdb
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Zi /Fdfirst.pdb /Fdlast.pdb -- a.c
// RUN: ls last.pdb
// RUN: not ls first.pdb

// PDB: Age: 1
// PDB: GUID: {6E65706F-7472-7420-7970-657320706462}
// PDB: Has Types: true
// PDB: Has IDs: true
// PDB: [TPI Stream]
// PDB: [IPI Stream]
// PDB: [Named Stream "/names"]

/// Always the same bytes.
// RUN: cmp vc140.pdb zi.pdb

/// Every way to compile: several sources, /MP, /Zs, /Yc.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Zi /Fdtwo.pdb -- a.c b.c
// RUN: ls two.pdb
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Zi /MP /Fdmp.pdb -- a.c b.c
// RUN: ls mp.pdb
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /Zs /Zi /Fdzs.pdb -- a.c
// RUN: ls zs.pdb
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Zi /Fdyc.pdb /Ycp.h /FIp.h /Fpp.pch -- a.c
// RUN: ls yc.pdb

/// A failed compile leaves one too.
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /Zi /Fdbad.pdb -- bad.c
// RUN: llvm-pdbutil dump -summary bad.pdb
// RUN: not ls bad.obj

/// None for /Z7 (the last one wins), no debug information, /E, /P and -###.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Z7 /Fdno.pdb -- a.c
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Zi /Z7 /Fdno.pdb -- a.c
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Fdno.pdb -- a.c
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /E /Zi /Fdno.pdb -- a.c
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /P /Zi /Fdno.pdb -- a.c
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Zi /Fdno.pdb -### -- a.c
// RUN: not ls no.pdb

/// The object does not depend on it.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Brepro /Z7 /Foo.obj -- a.c
// RUN: mv o.obj z7.obj
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Brepro /Zi /Fdo.pdb /Foo.obj -- a.c
// RUN: cmp o.obj z7.obj

/// An existing PDB, here as a linker would write it, keeps its contents and
/// gets a new time.
// RUN: llvm-pdbutil yaml2pdb -pdb=linker.pdb linker.yaml
// RUN: cp linker.pdb saved.pdb
// RUN: %python -c "import os; os.utime('linker.pdb', (10**9, 10**9))"
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Zi /Fdlinker.pdb -- a.c
// RUN: cmp linker.pdb saved.pdb
// RUN: %python -c "import os; assert os.path.getmtime('linker.pdb') > 1.5 * 10**9"

/// A directory that does not exist, a file that is no program database: C1041, no object.
// RUN: rm -f a.obj
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /Zi /Fdnodir/x.pdb -- a.c 2>&1 | FileCheck --check-prefix=C1041 %s
// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /c /Zi /Fdtext.pdb -- a.c 2>&1 | FileCheck --check-prefix=C1041 %s
// RUN: not ls a.obj
// RUN: FileCheck --check-prefix=TEXT --input-file=text.pdb %s
// C1041: a.c: fatal error C1041: cannot open program database '{{.+}}{{x|text}}.pdb'; if multiple CL.EXE write to the same .PDB file, please use /FS
// TEXT: not a program database

/// Many compilers, one file: all succeed, no temporary file is left.
// RUN: %python par.py %clang_cl --target=x86_64-pc-windows-msvc /c /Zi /Fdpar/p.pdb
// RUN: llvm-pdbutil dump -summary -streams par/p.pdb | FileCheck --check-prefix=PDB %s

//--- a.c
struct A { int x; };
int a(struct A *p) { return p->x; }
//--- b.c
int b(void) { return 1; }
//--- bad.c
int bad(void) { return zz; }
//--- p.h
struct P { int z; };
//--- text.pdb
not a program database
//--- linker.yaml
---
PdbStream:
  Age: 3
  Guid: '{01234567-89AB-CDEF-0123-456789ABCDEF}'
  Signature: 7
  Features: [ VC140 ]
  Version: VC70
...
//--- par.py
import os, subprocess, sys
os.mkdir('par')
for _ in range(5):
    if os.path.exists('par/p.pdb'):
        os.remove('par/p.pdb')
    procs = [subprocess.Popen(sys.argv[1:] + ['/Fopar/%d.obj' % i, '--', 'a.c'])
             for i in range(8)]
    codes = [p.wait() for p in procs]
    assert codes == [0] * 8, codes
assert sorted(os.listdir('par')) == ['%d.obj' % i for i in range(8)] + ['p.pdb']
