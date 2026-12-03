#pragma once
namespace { struct U { U(); }; }
inline int l1() { try { return 0; } catch (...) { return 1; } }
inline void l2() { U u; }
inline void l3() { int x; }
inline void l4(int p) {}
