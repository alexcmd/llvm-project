// CL-ALIGNAS-UNDERALIGNED: cl 19.44 (observed) ignores an alignas below the
// natural alignment: silently on a variable, member or reference, after a
// ptr-operator or in front; C4359 on a class or an enum (which cl accepts).
// CL-C4324: C4324 for a struct padded because of an alignment specifier.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -Wno-microsoft-packing-sensitive-alignment -std=c++20 -DCL -fsyntax-only -verify=cl %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -std=c++20 -fsyntax-only -verify=std %s

int * alignas(2) gp; // std-error {{'alignas' attribute cannot be applied to types}}
int * alignas(1) gp1; // std-error {{'alignas' attribute cannot be applied to types}}
int * alignas(short) gp2; // std-error {{'alignas' attribute cannot be applied to types}}
int * alignas(0) gp3; // std-error {{'alignas' attribute cannot be applied to types}}
int * alignas(3) gp4; // cl-error {{requested alignment is not a power of 2}} std-error {{'alignas' attribute cannot be applied to types}}
int gi;
int & alignas(2) gr = gi; // std-error {{'alignas' attribute cannot be applied to types}}
alignas(2) int * gf; // std-error {{requested alignment is less than minimum alignment of 8 for type 'int *'}}
alignas(1) alignas(2) int gm; // std-error {{requested alignment is less than minimum alignment of 4 for type 'int'}}
alignas(4) double gd; // std-error {{requested alignment is less than minimum alignment of 8 for type 'double'}}
template <int N> struct QN { alignas(N) int x; }; // std-error {{requested alignment is less than minimum alignment of 4 for type 'int'}}
QN<2> qn; // std-note {{in instantiation}}
template <class T> struct QT { T * alignas(2) x; }; // std-error {{'alignas' attribute cannot be applied to types}}
template struct QT<int>;
void loc() {
  int * alignas(2) p = nullptr; // std-error {{'alignas' attribute cannot be applied to types}}
  alignas(2) int x = 0; // std-error {{requested alignment is less than minimum alignment of 4 for type 'int'}}
  (void)p; (void)x;
}
#ifdef CL
// The alignment stays the natural one.
static_assert(alignof(decltype(gp)) == 8);
static_assert(sizeof(QT<int>) == 8 && alignof(QT<int>) == 8);
static_assert(sizeof(QN<2>) == 4 && alignof(QN<2>) == 4);
#endif
struct alignas(2) S2 { int x; }; // cl-warning {{'S2': Alignment specifier is less than actual alignment (4), and will be ignored.}} std-error {{requested alignment is less than minimum alignment of 4 for type 'S2'}}
enum alignas(2) E2 : int { A }; // cl-warning {{'E2': Alignment specifier is less than actual alignment (4), and will be ignored.}} std-error {{'alignas' attribute cannot be applied to an enumeration}}
enum alignas(8) E8 : int { B }; // std-error {{'alignas' attribute cannot be applied to an enumeration}}
#ifdef CL
static_assert(alignof(S2) == 4);
#endif
void par(int * alignas(2) p); // cl-error {{'alignas' attribute applies to variables, data members and tag types only}} std-error {{'alignas' attribute cannot be applied to types}}

// C4324 (level 4).
struct P1 { char c; int * alignas(32) p; }; // cl-warning {{'P1': structure was padded due to alignment specifier}} std-error {{'alignas' attribute cannot be applied to types}}
struct P2 { char c; alignas(32) int * p; }; // cl-warning {{'P2': structure was padded due to alignment specifier}}
struct alignas(32) P3 { char c; }; // cl-warning {{'P3': structure was padded due to alignment specifier}}
struct alignas(32) P4 { char c[32]; };
struct P6 { alignas(8) long long a; char c; };
template <class T> struct P7 { char c; T * alignas(32) p; }; // cl-warning {{'P7<int>': structure was padded due to alignment specifier}} std-error {{'alignas' attribute cannot be applied to types}}
P7<int> p7;
union U1 { char c; alignas(32) int x; }; // cl-warning {{'U1': structure was padded due to alignment specifier}}
#ifdef CL
static_assert(sizeof(P1) == 64 && sizeof(P3) == 32);
#endif

// On a member the alignas below the natural alignment acts as
// __declspec(align(n)): under #pragma pack it raises the member, and it is the
// record's required alignment (cl 19.44 x64 and x86, F66).
#pragma pack(push, 1)
struct P { char c; alignas(2) int x; }; // cl-warning {{'P': structure was padded due to alignment specifier}} std-error {{requested alignment is less than minimum alignment of 4 for type 'int'}}
struct Q { char c; alignas(2) long long y; }; // cl-warning {{'Q': structure was padded due to alignment specifier}} std-error {{requested alignment is less than minimum alignment of 8 for type 'long long'}}
struct Q8 { char c; alignas(8) long long y; };
struct Q4 { char c; alignas(4) double y; }; // cl-warning {{'Q4': structure was padded due to alignment specifier}} std-error {{requested alignment is less than minimum alignment of 8 for type 'double'}}
#pragma pack(pop)
#pragma pack(push, 2)
struct R1 { char c; alignas(1) int x; }; // cl-warning {{'R1': structure was padded due to alignment specifier}} std-error {{requested alignment is less than minimum alignment of 4 for type 'int'}}
struct R4 { char c; alignas(4) long long y; }; // cl-warning {{'R4': structure was padded due to alignment specifier}} std-error {{requested alignment is less than minimum alignment of 8 for type 'long long'}}
#pragma pack(pop)
struct N1 { char c; alignas(2) int x; }; // std-error {{requested alignment is less than minimum alignment of 4 for type 'int'}}
#pragma pack(push, 1)
struct N1O { char c; N1 n; }; // cl-warning {{'N1O': structure was padded due to alignment specifier}}
#pragma pack(pop)
template <int N> struct PT { char c; alignas(N) int x; }; // std-error {{requested alignment is less than minimum alignment of 4 for type 'int'}}
#pragma pack(push, 1)
struct PTO { char c; PT<2> p; }; // cl-warning {{'PTO': structure was padded due to alignment specifier}} std-note {{in instantiation}}
#pragma pack(pop)
#ifdef CL
static_assert(sizeof(P) == 6 && alignof(P) == 2 && __builtin_offsetof(P, x) == 2);
static_assert(sizeof(Q) == 10 && alignof(Q) == 2 && __builtin_offsetof(Q, y) == 2);
static_assert(sizeof(Q8) == 16 && __builtin_offsetof(Q8, y) == 8);
static_assert(sizeof(Q4) == 12 && __builtin_offsetof(Q4, y) == 4);
static_assert(sizeof(R1) == 6 && __builtin_offsetof(R1, x) == 2);
static_assert(sizeof(R4) == 12 && __builtin_offsetof(R4, y) == 4);
static_assert(sizeof(N1) == 8 && alignof(N1) == 4 && __builtin_offsetof(N1, x) == 4);
static_assert(sizeof(N1O) == 10 && __builtin_offsetof(N1O, n) == 2);
static_assert(sizeof(PT<2>) == 8 && sizeof(PTO) == 10 && __builtin_offsetof(PTO, p) == 2);
// A variable keeps its natural alignment.
alignas(2) int gv2; // std-error {{requested alignment is less than minimum alignment of 4 for type 'int'}}
static_assert(__alignof(gv2) == 4);
#endif

// C4359 on a member: only when the type itself requires more.
struct alignas(16) A16 { char c; }; // cl-warning {{'A16': structure was padded due to alignment specifier}}
typedef __declspec(align(16)) int I16;
struct H16 { A16 a; };
struct H8 { char c; alignas(8) int m; }; // cl-warning {{'H8': structure was padded due to alignment specifier}}
struct SI { int a; char b; };
struct M1 { char c; alignas(2) A16 m; }; // cl-warning {{'M1::m': Alignment specifier is less than actual alignment (16), and will be ignored.}} cl-warning {{'M1': structure was padded due to alignment specifier}} std-error {{requested alignment is less than minimum alignment of 16 for type 'A16'}}
struct M2 { char c; alignas(2) I16 m; }; // cl-warning {{'M2::m': Alignment specifier is less than actual alignment (16), and will be ignored.}} cl-warning {{'M2': structure was padded due to alignment specifier}} std-error {{requested alignment is less than minimum alignment of 16 for type 'I16' (aka 'int')}}
struct M3 { char c; alignas(2) H16 m; }; // cl-warning {{'M3::m': Alignment specifier is less than actual alignment (16), and will be ignored.}} std-error {{requested alignment is less than minimum alignment of 16 for type 'H16'}}
struct M4 { char c; alignas(2) H8 m; }; // cl-warning {{'M4::m': Alignment specifier is less than actual alignment (8), and will be ignored.}} std-error {{requested alignment is less than minimum alignment of 8 for type 'H8'}}
struct M5 { char c; alignas(2) SI m; }; // std-error {{requested alignment is less than minimum alignment of 4 for type 'SI'}}
struct M6 { char c; alignas(2) A16 m[2]; }; // cl-warning {{'M6::m': Alignment specifier is less than actual alignment (16), and will be ignored.}} cl-warning {{'M6': structure was padded due to alignment specifier}} std-error {{requested alignment is less than minimum alignment of 16 for type 'A16[2]'}}
struct M7 { char c; __declspec(align(2)) A16 m; }; // cl-warning {{'M7': structure was padded due to alignment specifier}}
alignas(2) A16 v16; // std-error {{requested alignment is less than minimum alignment of 16 for type 'A16'}}
#ifdef CL
static_assert(sizeof(M1) == 32 && sizeof(M3) == 32 && sizeof(M4) == 24 && sizeof(M5) == 12 && sizeof(M6) == 48);
#endif
