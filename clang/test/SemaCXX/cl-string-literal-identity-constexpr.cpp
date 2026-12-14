// RUN: %clang_cc1 -std=c++20 -fsyntax-only -triple x86_64-pc-windows-msvc -fms-compatibility -fms-extensions -verify=cl %s
// RUN: %clang_cc1 -std=c++20 -fsyntax-only -triple x86_64-pc-windows-msvc -verify=std %s

// cl: repeated evaluations of one string literal expression are one object in
// constant evaluation; pointer difference / comparison across them is a
// constant. {fmt} 10.x basic_format_string converts FMT_STRING twice and
// subtracts the two views' pointers (format-inl.h:61). Without
// -fms-compatibility the upstream rule (distinct objects) stays.
// cl-no-diagnostics

constexpr const char *lit() {
  return "ab";
}

static_assert(lit() + 1 - lit() == 1); // std-error {{not an integral constant expression}}
static_assert(lit() < lit() + 1);      // std-error {{not an integral constant expression}} \
                                       // std-note {{comparison between pointers to unrelated objects}}
static_assert(lit() == lit());         // std-error {{not an integral constant expression}} \
                                       // std-note {{comparison of addresses of potentially overlapping literals has unspecified value}}

// Reduction of {fmt} 10.2.1 FMT_STRING + basic_format_string.
struct View { const char *p; unsigned n; };
struct CompileString {
  constexpr operator View() const { return {"{}{}", 4}; }
};
struct Parse {
  View s;
  constexpr void advance_to(const char *it) { s.p += it - s.p; } // std-note {{subexpression not valid in a constant expression}}
};
struct FormatString {
  View str;
  consteval FormatString(const CompileString &cs) : str(cs) {
    Parse ctx{cs};                     // second conversion: second evaluation
    ctx.advance_to(str.p + 1);         // std-note {{in call to}}
  }
};
void use() {
  FormatString f = CompileString{};    // std-error {{call to consteval function}} std-note {{in call to}}
  (void)f;
}
