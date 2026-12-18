// REQUIRES: system-windows
// RUN: %libomp-compile
// RUN: env OMP_NUM_THREADS=4 %libomp-run 4 2>&1 | FileCheck %s --implicit-check-not=OMP:
// RUN: env OMP_NUM_THREADS=+4 %libomp-run 4 2>&1 | FileCheck %s --implicit-check-not=OMP:
// RUN: env OMP_NUM_THREADS=04 %libomp-run 4 2>&1 | FileCheck %s --implicit-check-not=OMP:
// RUN: env "OMP_NUM_THREADS=4 " %libomp-run 4 2>&1 | FileCheck %s --implicit-check-not=OMP:
// RUN: env OMP_NUM_THREADS=8191 %libomp-run 8191 2>&1 | FileCheck %s --implicit-check-not=OMP:
// RUN: env OMP_NUM_THREADS=8192 %libomp-run 8192 2>&1 | FileCheck %s --implicit-check-not=OMP:
// RUN: env OMP_NUM_THREADS=8193 %libomp-run 8192 2>&1 | FileCheck %s --implicit-check-not=OMP:
// RUN: env OMP_NUM_THREADS=100000 %libomp-run 8192 2>&1 | FileCheck %s --implicit-check-not=OMP:
// RUN: env OMP_NUM_THREADS=2147483647 %libomp-run 8192 2>&1 | FileCheck %s --implicit-check-not=OMP:
// RUN: env OMP_NUM_THREADS=2147483648 %libomp-run 0 2>&1 | FileCheck %s --implicit-check-not=OMP:
// RUN: env OMP_NUM_THREADS=4294967297 %libomp-run 0 2>&1 | FileCheck %s --implicit-check-not=OMP:
// RUN: env OMP_NUM_THREADS=0 %libomp-run 0 2>&1 | FileCheck %s --implicit-check-not=OMP:
// RUN: env OMP_NUM_THREADS=-2 %libomp-run 0 2>&1 | FileCheck %s --implicit-check-not=OMP:
// RUN: env OMP_NUM_THREADS=2,3 %libomp-run 0 2>&1 | FileCheck %s --implicit-check-not=OMP:
// RUN: env OMP_NUM_THREADS=, %libomp-run 0 2>&1 | FileCheck %s --implicit-check-not=OMP:
// RUN: env OMP_NUM_THREADS=3, %libomp-run 0 2>&1 | FileCheck %s --implicit-check-not=OMP:
// RUN: env "OMP_NUM_THREADS= 4" %libomp-run 0 2>&1 | FileCheck %s --implicit-check-not=OMP:
// RUN: env OMP_NUM_THREADS=abc %libomp-run 0 2>&1 | FileCheck %s --implicit-check-not=OMP:
// RUN: env OMP_NUM_THREADS=4abc %libomp-run 0 2>&1 | FileCheck %s --implicit-check-not=OMP:
// RUN: env OMP_NUM_THREADS=all %libomp-run 0 2>&1 | FileCheck %s --implicit-check-not=OMP:
//
// openrt F206: on Windows OMP_NUM_THREADS follows vcomp (cl /openmp): an
// optional sign, digits, trailing white space only; 1..INT_MAX capped at
// 8192; anything else keeps the default (argument 0 = omp_get_num_procs());
// no OMP: message in any case.
// CHECK: ok
#include <omp.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
  int expect = argc > 1 ? atoi(argv[1]) : 0;
  if (expect == 0)
    expect = omp_get_num_procs();
  int n = omp_get_max_threads();
  int team = 0;
  if (n <= 64) {
#pragma omp parallel
#pragma omp single
    team = omp_get_num_threads();
    if (team != n) {
      printf("FAIL: team %d, nthreads-var %d\n", team, n);
      return 1;
    }
  }
  if (n != expect) {
    printf("FAIL: nthreads-var %d, expected %d\n", n, expect);
    return 1;
  }
  printf("ok\n");
  return 0;
}
