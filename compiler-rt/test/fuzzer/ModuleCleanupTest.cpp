// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

// openrt F244: registers three fake modules and takes one back, as a DLL built
// by cl does when it is unloaded. libFuzzer clears the counters of the modules
// it knows before each run and must leave the others alone.

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

extern "C" {
void __sanitizer_cov_8bit_counters_init(uint8_t *Start, uint8_t *Stop);
void __sanitizer_cov_pcs_init(const uintptr_t *Beg, const uintptr_t *End);
void __sanitizer_cov_8bit_counters_cleanup(uint8_t *Start, uint8_t *Stop);
void __sanitizer_cov_pcs_cleanup(const uintptr_t *Beg, const uintptr_t *End);
void __sanitizer_cov_trace_pc_guard_cleanup(uint32_t *Start, uint32_t *Stop);
}

static void Dummy() {}

struct FakeModule {
  uint8_t Counters[2];
  uintptr_t PCs[4];
  void Init() {
    for (int I = 0; I < 4; I += 2) {
      PCs[I] = reinterpret_cast<uintptr_t>(&Dummy);
      PCs[I + 1] = 1; // a function entry
    }
    __sanitizer_cov_8bit_counters_init(Counters, Counters + 2);
    __sanitizer_cov_pcs_init(PCs, PCs + 4);
  }
  void Cleanup() {
    __sanitizer_cov_pcs_cleanup(PCs, PCs + 4);
    __sanitizer_cov_8bit_counters_cleanup(Counters, Counters + 2);
  }
};
static FakeModule A, B, C;

static bool Registered = []() {
#ifdef GUARD
  static uint32_t Guards[2];
  __sanitizer_cov_trace_pc_guard_cleanup(Guards, Guards + 2);
#endif
  A.Init();
  B.Init();
  C.Init();
  B.Cleanup();
  B.Cleanup(); // no longer known: ignored
  // Not the registered range: ignored.
  __sanitizer_cov_pcs_cleanup(C.PCs, C.PCs + 2);
  __sanitizer_cov_pcs_cleanup(C.PCs + 2, C.PCs + 4);
  __sanitizer_cov_8bit_counters_cleanup(C.Counters, C.Counters + 1);
  __sanitizer_cov_8bit_counters_cleanup(C.Counters + 1, C.Counters + 2);
  return true;
}();

static void Check(bool Ok, const char *What) {
  if (Ok) return;
  fprintf(stderr, "FAILED: %s\n", What);
  abort();
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *Data, size_t Size) {
  static int Run;
  switch (++Run) {
  case 1:
    A.Counters[0] = B.Counters[0] = C.Counters[0] = 7;
    break;
  case 2:
    Check(A.Counters[0] == 0 && C.Counters[0] == 0, "known modules cleared");
    Check(B.Counters[0] == 7, "removed module left alone");
    A.Cleanup();
    A.Counters[0] = C.Counters[0] = 7;
    break;
  case 3:
    Check(A.Counters[0] == 7, "module removed during a run");
    Check(C.Counters[0] == 0, "last module still known");
    B.Init();
    B.Counters[0] = 7;
    break;
  case 4:
    Check(B.Counters[0] == 0, "module registered again");
    fprintf(stderr, "ALL CHECKS PASSED\n");
    break;
  }
  return 0;
}
