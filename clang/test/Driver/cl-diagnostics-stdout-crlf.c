// REQUIRES: system-windows
// F50: the diagnostics on the standard output end their lines as cl: CRLF.

// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs -- %s >%t.out
// RUN: %python -c "d = open(r'%t.out', 'rb').read(); assert b'error' in d and d.count(b'\r\n') == d.count(b'\n') > 3 and b'\r\r' not in d, d"

int x = nope;
