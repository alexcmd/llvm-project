// REQUIRES: x86-registered-target
// CL-BMM-INTRINSICS: the AVX512BMM intrinsics under the names and operand
// orders of cl 19.51 (toolset 14.51). The ASM lines are the instructions cl
// /O2 emits for the same functions (observed on cl's object code): the first
// operand of the bmac forms is the destination register, the merge-masking
// forms take (passthrough, mask, source).
//
// RUN: %clang_cc1 -x c -flax-vector-conversions=none -ffreestanding %s -triple=x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -target-feature +avx512bmm -target-feature +avx512vl -O1 -emit-llvm -o - -Wall -Werror | FileCheck %s --check-prefix=IR
// RUN: %clang_cc1 -x c++ -flax-vector-conversions=none -ffreestanding %s -triple=x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -target-feature +avx512bmm -target-feature +avx512vl -O1 -emit-llvm -o - -Wall -Werror | FileCheck %s --check-prefix=IR
// RUN: %clang_cc1 -x c++ -flax-vector-conversions=none -ffreestanding %s -triple=x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -target-feature +avx512bmm -target-feature +avx512vl -O1 -emit-llvm -o - -Wall -Werror -fexperimental-new-constant-interpreter | FileCheck %s --check-prefix=IR
// RUN: %clang_cc1 -x c -flax-vector-conversions=none -ffreestanding %s -triple=x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -target-feature +avx512bmm -target-feature +avx512vl -O2 -S -o - -Wall -Werror | FileCheck %s --check-prefix=ASM

#include <immintrin.h>
#include "builtin_test_helpers.h"

#ifdef __cplusplus
extern "C" {
#endif

__m512i test_mm512_bmacor16x16x16_epi16(__m512i a, __m512i b, __m512i c) {
  // IR-LABEL: @test_mm512_bmacor16x16x16_epi16(
  // IR-DAG: [[AV:%.*]] = bitcast <8 x i64> %a to <32 x i16>
  // IR-DAG: [[BV:%.*]] = bitcast <8 x i64> %b to <32 x i16>
  // IR-DAG: [[CV:%.*]] = bitcast <8 x i64> %c to <32 x i16>
  // IR: call <32 x i16> @llvm.x86.avx512.vbmacor.v32hi(<32 x i16> [[AV]], <32 x i16> [[BV]], <32 x i16> [[CV]])
  // ASM-LABEL: test_mm512_bmacor16x16x16_epi16:
  // ASM-DAG: vmovdqa64 (%rcx), %zmm0
  // ASM-DAG: vmovdqa64 (%rdx), %zmm1
  // ASM: vbmacor16x16x16 (%r8), %zmm1, %zmm0
  return _mm512_bmacor16x16x16_epi16(a, b, c);
}

__m512i test_mm512_bmacxor16x16x16_epi16(__m512i a, __m512i b, __m512i c) {
  // IR-LABEL: @test_mm512_bmacxor16x16x16_epi16(
  // IR-DAG: [[AV:%.*]] = bitcast <8 x i64> %a to <32 x i16>
  // IR-DAG: [[BV:%.*]] = bitcast <8 x i64> %b to <32 x i16>
  // IR-DAG: [[CV:%.*]] = bitcast <8 x i64> %c to <32 x i16>
  // IR: call <32 x i16> @llvm.x86.avx512.vbmacxor.v32hi(<32 x i16> [[AV]], <32 x i16> [[BV]], <32 x i16> [[CV]])
  // ASM-LABEL: test_mm512_bmacxor16x16x16_epi16:
  // ASM: vbmacxor16x16x16 (%r8), %zmm1, %zmm0
  return _mm512_bmacxor16x16x16_epi16(a, b, c);
}

__m256i test_mm256_bmacor16x16x16_epi16(__m256i a, __m256i b, __m256i c) {
  // IR-LABEL: @test_mm256_bmacor16x16x16_epi16(
  // IR-DAG: [[AV:%.*]] = bitcast <4 x i64> %a to <16 x i16>
  // IR-DAG: [[BV:%.*]] = bitcast <4 x i64> %b to <16 x i16>
  // IR-DAG: [[CV:%.*]] = bitcast <4 x i64> %c to <16 x i16>
  // IR: call <16 x i16> @llvm.x86.avx512.vbmacor.v16hi(<16 x i16> [[AV]], <16 x i16> [[BV]], <16 x i16> [[CV]])
  // ASM-LABEL: test_mm256_bmacor16x16x16_epi16:
  // ASM: vbmacor16x16x16 (%r8), %ymm1, %ymm0
  return _mm256_bmacor16x16x16_epi16(a, b, c);
}

__m256i test_mm256_bmacxor16x16x16_epi16(__m256i a, __m256i b, __m256i c) {
  // IR-LABEL: @test_mm256_bmacxor16x16x16_epi16(
  // IR: call <16 x i16> @llvm.x86.avx512.vbmacxor.v16hi(
  // ASM-LABEL: test_mm256_bmacxor16x16x16_epi16:
  // ASM: vbmacxor16x16x16 (%r8), %ymm1, %ymm0
  return _mm256_bmacxor16x16x16_epi16(a, b, c);
}

__m512i test_mm512_mask_bitrev_epi8(__m512i w, __mmask64 k, __m512i a) {
  // IR-LABEL: @test_mm512_mask_bitrev_epi8(
  // IR: call <64 x i8> @llvm.bitreverse.v64i8(
  // IR: select <64 x i1> %{{.*}}, <64 x i8> %{{.*}}, <64 x i8> %{{.*}}
  // ASM-LABEL: test_mm512_mask_bitrev_epi8:
  // ASM-DAG: vmovdqa64 (%rcx), %zmm0
  // ASM-DAG: kmovq %rdx, %k1
  // ASM: vbitrevb (%r8), %zmm0 {%k1}
  return _mm512_mask_bitrev_epi8(w, k, a);
}

__m256i test_mm256_mask_bitrev_epi8(__m256i w, __mmask32 k, __m256i a) {
  // IR-LABEL: @test_mm256_mask_bitrev_epi8(
  // IR: call <32 x i8> @llvm.bitreverse.v32i8(
  // ASM-LABEL: test_mm256_mask_bitrev_epi8:
  // ASM-DAG: vmovdqa (%rcx), %ymm0
  // ASM-DAG: kmovd %edx, %k1
  // ASM: vbitrevb (%r8), %ymm0 {%k1}
  return _mm256_mask_bitrev_epi8(w, k, a);
}

__m128i test_mm_bitrev_epi8(__m128i a) {
  // IR-LABEL: @test_mm_bitrev_epi8(
  // IR: call <16 x i8> @llvm.bitreverse.v16i8(
  // ASM-LABEL: test_mm_bitrev_epi8:
  // ASM: vbitrevb (%rcx), %xmm0
  return _mm_bitrev_epi8(a);
}

__m128i test_mm_mask_bitrev_epi8(__m128i w, __mmask16 k, __m128i a) {
  // IR-LABEL: @test_mm_mask_bitrev_epi8(
  // IR: call <16 x i8> @llvm.bitreverse.v16i8(
  // IR: select <16 x i1> %{{.*}}, <16 x i8> %{{.*}}, <16 x i8> %{{.*}}
  // ASM-LABEL: test_mm_mask_bitrev_epi8:
  // ASM-DAG: vmovdqa (%rcx), %xmm0
  // ASM-DAG: kmovd %edx, %k1
  // ASM: vbitrevb (%r8), %xmm0 {%k1}
  return _mm_mask_bitrev_epi8(w, k, a);
}

__m128i test_mm_maskz_bitrev_epi8(__mmask16 k, __m128i a) {
  // IR-LABEL: @test_mm_maskz_bitrev_epi8(
  // IR: call <16 x i8> @llvm.bitreverse.v16i8(
  // IR: select <16 x i1> %{{.*}}, <16 x i8> %{{.*}}, <16 x i8> zeroinitializer
  // ASM-LABEL: test_mm_maskz_bitrev_epi8:
  // ASM: kmovd %ecx, %k1
  // ASM: vbitrevb (%rdx), %xmm0 {%k1} {z}
  return _mm_maskz_bitrev_epi8(k, a);
}

#ifdef __cplusplus
}
#endif

// Mask 0x5555: even bytes are bit-reversed, odd bytes come from the first
// operand (mask) or are zero (maskz).
TEST_CONSTEXPR(match_v16qi(_mm_bitrev_epi8((__m128i)(__v16qi){
    0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, (char)0x80,
    0x00, (char)0xFF, 0x0F, (char)0xF0, 0x33, (char)0xCC, 0x55, (char)0xAA}),
    (char)0x80, 0x40, 0x20, 0x10, 0x08, 0x04, 0x02, 0x01,
    0x00, (char)0xFF, (char)0xF0, 0x0F, (char)0xCC, 0x33, (char)0xAA, 0x55));
TEST_CONSTEXPR(match_v16qi(_mm_mask_bitrev_epi8(
    (__m128i)(__v16qi){(char)0x99, (char)0x99, (char)0x99, (char)0x99, (char)0x99, (char)0x99, (char)0x99, (char)0x99,
                       (char)0x99, (char)0x99, (char)0x99, (char)0x99, (char)0x99, (char)0x99, (char)0x99, (char)0x99},
    (__mmask16)0x5555,
    (__m128i)(__v16qi){0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, (char)0x80,
                       0x00, (char)0xFF, 0x0F, (char)0xF0, 0x33, (char)0xCC, 0x55, (char)0xAA}),
    (char)0x80, (char)0x99, 0x20, (char)0x99, 0x08, (char)0x99, 0x02, (char)0x99,
    0x00, (char)0x99, (char)0xF0, (char)0x99, (char)0xCC, (char)0x99, (char)0xAA, (char)0x99));
TEST_CONSTEXPR(match_v16qi(_mm_maskz_bitrev_epi8((__mmask16)0x5555,
    (__m128i)(__v16qi){0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x40, (char)0x80,
                       0x00, (char)0xFF, 0x0F, (char)0xF0, 0x33, (char)0xCC, 0x55, (char)0xAA}),
    (char)0x80, 0x00, 0x20, 0x00, 0x08, 0x00, 0x02, 0x00,
    0x00, 0x00, (char)0xF0, 0x00, (char)0xCC, 0x00, (char)0xAA, 0x00));
