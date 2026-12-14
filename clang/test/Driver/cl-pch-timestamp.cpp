// F150: in cl mode /Yc records no input time stamps in the PCH (cl.exe never
// checks them at /Yu); /Yu and clang mode are unchanged.
// RUN: %clang_cl -Werror /Ycpchfile.h /FIpchfile.h /c -### -- %s 2>&1 \
// RUN:   | FileCheck -check-prefix=YC %s
// YC: "-emit-pch"
// YC-SAME: "-fno-pch-timestamp"
// YC: "-emit-obj"
// YC-NOT: "-fno-pch-timestamp"

// RUN: %clang_cl -Werror /Yupchfile.h /FIpchfile.h /c -### -- %s 2>&1 \
// RUN:   | FileCheck -check-prefix=YU %s
// YU: "-emit-obj"
// YU-NOT: "-fno-pch-timestamp"

// RUN: %clang -x c++-header -### -- %s 2>&1 | FileCheck -check-prefix=GNU %s
// GNU: "-emit-pch"
// GNU-NOT: "-fno-pch-timestamp"
