// openrt F244: a fuzz target built with ASan that uses the STL containers with
// ASan annotations links with libFuzzer in every C runtime. libFuzzer recorded
// annotate_string=0 and the others, the target records 1: lld-link and link.exe
// refuse that mix. The two share the template instances the linker keeps, so
// the annotations must stay right and a run must stay clean.
// RUN: %clang_cl -fsanitize=address -fsanitize=fuzzer -std:c++17 -MT %s %Fe%t-mt
// RUN: %run %t-mt -seed=1 -runs=2000 2>&1 | FileCheck %s
// RUN: %clang_cl -fsanitize=address -fsanitize=fuzzer -std:c++17 -MD %s %Fe%t-md
// RUN: %run %t-md -seed=1 -runs=2000 2>&1 | FileCheck %s
// RUN: %clang_cl -fsanitize=address -fsanitize=fuzzer -std:c++17 -MTd %s %Fe%t-mtd
// RUN: %run %t-mtd -seed=1 -runs=2000 2>&1 | FileCheck %s
// RUN: %clang_cl -fsanitize=address -fsanitize=fuzzer -std:c++17 -MDd %s %Fe%t-mdd
// RUN: %run %t-mdd -seed=1 -runs=2000 2>&1 | FileCheck %s
// The annotations of the target still work.
// RUN: %clang_cl -fsanitize=address -fsanitize=fuzzer -std:c++17 -DREAD_PAST_SIZE -MD %s %Fe%t-bad
// RUN: not %run %t-bad -seed=1 -runs=2000 2>&1 | FileCheck %s --check-prefix=BAD
// CHECK-NOT: ERROR
// CHECK: Done 2000 runs
// BAD: AddressSanitizer: container-overflow

#include <optional>
#include <stddef.h>
#include <stdint.h>
#include <string>
#include <vector>

static volatile int Sink;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *Data, size_t Size) {
  std::vector<uint8_t> V;
  std::string S;
  for (size_t I = 0; I < Size; ++I) {
    V.push_back(Data[I]);
    S += static_cast<char>(Data[I]);
  }
  std::optional<std::string> O;
  if (Size)
    O = S;
  Sink = static_cast<int>(V.size() + (O ? O->size() : 0));
#ifdef READ_PAST_SIZE
  V.reserve(64);
  V.push_back(1);
  Sink = V.data()[V.size() + 8];
#endif
  return 0;
}
