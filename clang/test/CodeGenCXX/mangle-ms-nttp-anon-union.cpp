// RUN: %clang_cc1 -triple x86_64-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++20 -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -triple i686-pc-windows-msvc -fms-extensions -fms-compatibility -fms-compatibility-version=19.44 -std=c++20 -emit-llvm -o - %s | FileCheck %s

// A union value in a class template argument whose active member is an
// anonymous struct or union: the member is mangled as <unnamed-tag> (cl 19.44,
// observed); clang crashed (the member has no name).

struct w1 { union { struct { int R; }; }; };
struct w4 { union { int R; struct { int W; }; }; };
struct w6 { union { union { int : 5; int R; }; }; };
template <auto t> void dummy() {}

void uses() {
  // CHECK: call void @"??$dummy@{{.*}}Uw1@@7T{{.*}}@1@<unnamed-tag>@2U{{.*}}@H0A@@@@@@YAXXZ"()
  dummy<w1{}>();
  // CHECK: call void @"??$dummy@{{.*}}Uw1@@7T{{.*}}@1@<unnamed-tag>@2U{{.*}}@H00@@@@@YAXXZ"()
  dummy<w1{1}>();
  // CHECK: call void @"??$dummy@{{.*}}Uw4@@7T{{.*}}@1@R@0A@@@@@YAXXZ"()
  dummy<w4{}>();
  // CHECK: call void @"??$dummy@{{.*}}Uw6@@7T{{.*}}@1@<unnamed-tag>@7T{{.*}}@R@0A@@@@@@YAXXZ"()
  dummy<w6{}>();
}
