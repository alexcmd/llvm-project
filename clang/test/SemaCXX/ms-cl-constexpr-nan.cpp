// CL-NAN-SIGN: cl.exe (14.51, /std:c++17 and later, with and without
// /permissive-) takes a NaN as the result of a constant expression; only a
// division by zero is not one (C2131).

// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc19.51.36260 -std=c++20 \
// RUN:   -fms-extensions -fms-compatibility -fms-cl-rules -fsyntax-only \
// RUN:   -verify=cl %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc19.51.36260 -std=c++20 \
// RUN:   -fms-extensions -fms-compatibility -fsyntax-only -verify=other %s

constexpr double Inf = __builtin_huge_val();
constexpr double NaN = __builtin_nan("");

constexpr double Mul = Inf * 0.0; // other-error {{must be initialized by a constant expression}} other-note {{produces a NaN}}
constexpr double Sub = Inf - Inf; // other-error {{must be initialized by a constant expression}} other-note {{produces a NaN}}
constexpr double Add = NaN + 1.0; // other-error {{must be initialized by a constant expression}} other-note {{produces a NaN}}

constexpr double f(double a, double b) { return a * b; } // other-note {{produces a NaN}}
constexpr double Call = f(Inf, 0.0); // other-error {{must be initialized by a constant expression}} other-note {{in call to 'f(}}

static_assert((Inf * 0.0) != (Inf * 0.0)); // other-error {{not an integral constant expression}} other-note {{produces a NaN}}

constexpr double Zero = 0.0;
constexpr double Div = 1.0 / Zero;   // cl-error {{must be initialized by a constant expression}} cl-note {{division by zero}} other-error {{must be initialized by a constant expression}} other-note {{division by zero}}
constexpr double Div0 = Zero / Zero; // cl-error {{must be initialized by a constant expression}} cl-note {{division by zero}} other-error {{must be initialized by a constant expression}} other-note {{division by zero}}
