// Test stand-in for the UCRT's INFINITY/NAN: float constant expressions
// spelled with the C library's own tokens, not clang's builtins (in C++ the
// NaN is the builtin, as an arithmetic NaN is no C++ constant expression).
#define _TEST_UCRT_HUGE 1e+300
#define INFINITY ((float)(_TEST_UCRT_HUGE * _TEST_UCRT_HUGE))
#ifdef __cplusplus
#define NAN (__builtin_nanf("0"))
#else
#define NAN (-(float)(INFINITY * 0.0F))
#endif
