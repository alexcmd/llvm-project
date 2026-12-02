// CL-ALIGNAS-UNDERALIGNED: cl 19.44 (observed) ignores an alignas below the
// natural alignment: silently on a variable, member or reference, after a
// ptr-operator or in front; C4359 on a class or an enum (which cl accepts).
// CL-C4324: C4324 for a struct padded because of an alignment specifier.

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-cl-rules -std=c++20 -DCL -fsyntax-only -verify=cl %s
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
struct alignas(2) S2 { int x; }; // cl-warning {{'S2': alignment specifier is less than actual alignment (4), and will be ignored}} std-error {{requested alignment is less than minimum alignment of 4 for type 'S2'}}
enum alignas(2) E2 : int { A }; // cl-warning {{'E2': alignment specifier is less than actual alignment (4), and will be ignored}} std-error {{'alignas' attribute cannot be applied to an enumeration}}
enum alignas(8) E8 : int { B }; // std-error {{'alignas' attribute cannot be applied to an enumeration}}
#ifdef CL
static_assert(alignof(S2) == 4);
#endif
void par(int * alignas(2) p); // cl-error {{'alignas' attribute cannot be applied to a function parameter}} std-error {{'alignas' attribute cannot be applied to types}}

// C4324 (level 4).
struct P1 { char c; int * alignas(32) p; }; // cl-warning {{'P1': structure was padded due to alignment specifier}} std-error {{'alignas' attribute cannot be applied to types}}
struct P2 { char c; alignas(32) int * p; }; // cl-warning {{'P2': structure was padded due to alignment specifier}}
struct alignas(32) P3 { char c; }; // cl-warning {{'P3': structure was padded due to alignment specifier}}
struct alignas(32) P4 { char c[32]; };
struct P6 { alignas(8) long long a; char c; };
template <class T> struct P7 { char c; T * alignas(32) p; }; // cl-warning {{'P7<int>': structure was padded due to alignment specifier}} std-error {{'alignas' attribute cannot be applied to types}}
P7<int> p7;
union U1 { char c; alignas(32) int x; };
#ifdef CL
static_assert(sizeof(P1) == 64 && sizeof(P3) == 32);
#endif
