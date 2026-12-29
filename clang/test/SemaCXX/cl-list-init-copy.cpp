// cl initializes an object of any class T from {a}, with an a of class T or of a
// class derived from it, by copying a (CWG1467); Clang does this for aggregates
// only (CWG2137) and prefers an initializer-list constructor otherwise. cl does
// not in a mem-initializer or a default member initializer. Every value here
// was computed by cl 14.51 with /std:c++17, /std:c++20 and /permissive-.
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Zs /std:c++17 -Xclang -verify=cl -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Zs /std:c++20 -Xclang -verify=cl -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Zs /std:c++17 /permissive- -Xclang -verify=cl -- %s
// RUN: %clang_cl --target=x86_64-pc-windows-msvc /c /Zs /std:c++17 -fno-ms-list-init-copy -DCWG2137 -Xclang -verify=cl -- %s
// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -std=c++17 -fsyntax-only -DCWG2137 -verify=cl %s
// cl-no-diagnostics

namespace std {
typedef decltype(sizeof(0)) size_t;
template <class E> class initializer_list {
  const E *First, *Last;

public:
  constexpr initializer_list(const E *F, const E *L) : First(F), Last(L) {}
  constexpr size_t size() const { return Last - First; }
};
}

struct Any {
  template <class T> constexpr Any(const T &) {}
};
enum { Copy = 1, Move, List };
#ifdef CWG2137
constexpr int CopyOrList = List, MoveOrList = List;
#else
constexpr int CopyOrList = Copy, MoveOrList = Move;
#endif
struct V {
  int How = 0;
  constexpr V() {}
  constexpr V(const V &) : How(Copy) {}
  constexpr V(V &&) : How(Move) {}
  constexpr V(std::initializer_list<Any>) : How(List) {}
};
struct D : V {
  constexpr D() {}
};
constexpr V a;
constexpr D d;
constexpr V &&moved(V &&v) { return static_cast<V &&>(v); }

constexpr V b1{a};
constexpr V b2 = {a};
constexpr V b3{d};
constexpr V b4{moved(V())};
static_assert(b1.How == CopyOrList && b2.How == CopyOrList, "");
static_assert(b3.How == CopyOrList && b4.How == MoveOrList, "");
static_assert(V{a}.How == CopyOrList, "");
constexpr V b5{{a}};
constexpr V b6{a, a};
static_assert(b5.How == List && b6.How == List, "");
constexpr V arg(V v) { return static_cast<V &&>(v).How == Move ? V() : v; }
constexpr int how(V v) { return v.How; }
static_assert(how({a}) == CopyOrList, "");
constexpr V ret() { return {a}; }
static_assert(ret().How == CopyOrList, "");
template <class T> constexpr int inTemplate(const T &t) {
  T u{t};
  return u.How;
}
static_assert(inTemplate(a) == CopyOrList, "");

// An element of an aggregate, but not a member or base that is initialized.
struct Agg {
  V v;
  int i;
};
constexpr Agg agg{{a}, 1};
constexpr V arr[1] = {{a}};
static_assert(agg.v.How == CopyOrList && arr[0].How == CopyOrList, "");
struct Mem {
  V v, w{a};
  V x[1];
  constexpr Mem() : v{a}, x{{a}} {}
};
static_assert(Mem().v.How == List && Mem().w.How == List, "");
static_assert(Mem().x[0].How == CopyOrList, "");
struct Base : V {
  constexpr Base() : V{a} {}
};
static_assert(Base().How == List, "");

// The conversion from {a} to a parameter of class V is the identity.
#ifndef CWG2137
constexpr int over(V) { return 1; }
constexpr int over(std::initializer_list<Any>) { return 2; }
static_assert(over({a}) == 1, "");
constexpr int conv(V) { return 1; }
constexpr int conv(Any) { return 2; }
static_assert(conv({a}) == 1, "");
#endif
