// REQUIRES: system-windows
// F50: the diagnostics on the standard output end their lines as cl: CRLF (cl 14.51 measured with /diagnostics:caret: file(line,column), the source line, the caret line).

// RUN: not %clang_cl --target=x86_64-pc-windows-msvc /nologo /Zs /diagnostics:caret -- %s >%t.out
// RUN: %python -c "d = open(r'%t.out', 'rb').read(); assert b'error' in d and d.count(b'\r\n') == d.count(b'\n') > 3 and b'\r\r' not in d, d"

int x = nope;
