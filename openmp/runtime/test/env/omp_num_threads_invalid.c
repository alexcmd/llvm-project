// RUN: %libomp-compile
// RUN: env OMP_NUM_THREADS=abc %libomp-run
// RUN: env OMP_NUM_THREADS=4abc %libomp-run
// RUN: env OMP_NUM_THREADS=" " %libomp-run
// RUN: env OMP_NUM_THREADS=abc KMP_WARNINGS=false %libomp-run
// RUN: env OMP_NUM_THREADS=3 %libomp-run 3
//
// An invalid OMP_NUM_THREADS is ignored with a warning: nthreads-var keeps its
// default. __kmp_init_nesting_mode() allocates __kmp_nested_nth.nth before the
// environment is parsed, so a failed parse left nth != NULL with used == 0 and
// __kmp_stg_parse_num_threads copied uninitialized heap into nthreads-var
// (a random omp_get_max_threads(), or "Out of heap memory" on Windows).
#include <omp.h>
#include <stdio.h>
#include <stdlib.h>

int main(int argc, char **argv) {
  int n = omp_get_max_threads();
  int expect = argc > 1 ? atoi(argv[1]) : 0;
  int ok = expect ? n == expect : (n >= 1 && n <= omp_get_num_procs());
  int team = 0;
#pragma omp parallel
#pragma omp single
  team = omp_get_num_threads();
  if (team < 1 || team > n)
    ok = 0;
  printf("max_threads %d team %d procs %d\n", n, team, omp_get_num_procs());
  if (!ok) {
    fprintf(stderr, "FAIL: unexpected nthreads-var %d\n", n);
    return 1;
  }
  return 0;
}
