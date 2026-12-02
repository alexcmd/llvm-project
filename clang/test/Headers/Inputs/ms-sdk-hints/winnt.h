// Test stand-in for the Windows SDK's prefetch hint macros: cl's
// _mm_prefetch encoding, one integer token each, and the intrinsic's
// declaration.
#define _MM_HINT_T0 1
#define _MM_HINT_T1 2
#define _MM_HINT_T2 3
#define _MM_HINT_NTA 0
void _mm_prefetch(char const *, int);
