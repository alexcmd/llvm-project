#pragma once
#pragma system_header
int g();
inline int sysp() { try { return g(); } catch (...) { return -1; } }
