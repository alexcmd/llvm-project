#pragma once
int g();
inline int sysf() { try { return g(); } catch (...) { return -1; } }
