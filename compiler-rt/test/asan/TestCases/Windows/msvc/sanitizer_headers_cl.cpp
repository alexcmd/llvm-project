// openrt F208: <sanitizer/*.h> in cl identity (no __clang__) offers what the
// cl 19.51 environment offers and rejects what it rejects (probes with
// cl /fsanitize=address): __sanitizer_copy_contiguous_container_annotations is
// declared with cl's signature and the ASan runtime has it; the five
// __asan_get_report_*_address functions and the headers cl's environment does
// not have (rtsan, safestack, tysan, ubsan) give nothing.
// RUN: %clang_cl_asan /Od %s %Fe%t
// RUN: %run %t 2>&1 | FileCheck %s
// CHECK: before=0
// CHECK: after=1
// RUN: not %clang_cl_asan /c /Od -DEXTRA_DECL %s -Fo%t-x.obj 2>&1 | FileCheck --check-prefix=DECL %s
// DECL: __asan_get_report_src_address
// RUN: not %clang_cl_asan /c /Od -DEXTRA_HDR=sanitizer/rtsan_interface.h -DNAME=__rtsan_enable %s -Fo%t-h.obj
// RUN: not %clang_cl_asan /c /Od -DEXTRA_HDR=sanitizer/safestack_interface.h -DNAME=__safestack_get_unsafe_stack_ptr %s -Fo%t-h.obj
// RUN: not %clang_cl_asan /c /Od -DEXTRA_HDR=sanitizer/tysan_interface.h -DNAME=__tysan_set_type_unknown %s -Fo%t-h.obj
// RUN: not %clang_cl_asan /c /Od -DEXTRA_HDR=sanitizer/ubsan_interface.h -DNAME=__ubsan_default_options %s -Fo%t-h.obj
// Control: the same TU form compiles for a header and a name cl has.
// RUN: %clang_cl_asan /c /Od -DEXTRA_HDR=sanitizer/lsan_interface.h -DNAME=__lsan_do_leak_check %s -Fo%t-h.obj

#if defined(EXTRA_HDR)
// The include goes on past compiler-rt's copy: an error (no such file, as with
// cl), or in this suite the test compiler's own resource copy, which is then
// empty under its include guard -- either way none of its names exists.
#define STR2(x) #x
#define STR(x) STR2(x)
#include STR(EXTRA_HDR)
void *p = (void *)&NAME;
#elif defined(EXTRA_DECL)
#include <sanitizer/asan_interface.h>
void *p = (void *)&__asan_get_report_src_address;
#else
#include <sanitizer/common_interface_defs.h>
#include <stdio.h>
#include <stdlib.h>
#include <type_traits>

static_assert(std::is_same<decltype(&__sanitizer_copy_contiguous_container_annotations),
                           void(__cdecl *)(const void *, const void *, const void *,
                                           const void *)>::value,
              "cl's signature");

int main() {
  char *a = (char *)malloc(64), *b = (char *)malloc(64);
  __sanitizer_annotate_contiguous_container(a, a + 64, a + 64, a + 10);
  printf("before=%d\n", __sanitizer_verify_contiguous_container(b, b + 10, b + 64));
  __sanitizer_copy_contiguous_container_annotations(a, a + 64, b, b + 64);
  printf("after=%d\n", __sanitizer_verify_contiguous_container(b, b + 10, b + 64));
  __sanitizer_annotate_contiguous_container(a, a + 64, a + 10, a + 64);
  __sanitizer_annotate_contiguous_container(b, b + 64, b + 10, b + 64);
  free(a);
  free(b);
  return 0;
}
#endif
