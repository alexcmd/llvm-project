// CL-C4700-LOOP: cl reports C4700 (level 1) for a use that no assignment
// precedes when it is reached first, also when a loop assigns the variable
// later, and C4701 (level 4) otherwise. 60 shapes were compared with cl 19.51.
// RUN: %clang_cl /c /Zs /W3 -Xclang -verify=c4700 -- %s
// RUN: %clang_cl /c /Zs /W4 -Xclang -verify=c4700,c4701 -- %s
// RUN: %clang_cl /c /Zs /W4 /TP -Xclang -verify=c4700,c4701 -- %s
void use(int);
int get(int);

void for1(int n) {
  int s; // c4700-note {{initialize}}
  for (int i = 0; i < n; i++) {
    use(s); // c4700-warning {{variable 's' is uninitialized when used here}}
    s = i;
  }
}
void do1(int n) {
  int s; // c4700-note {{initialize}}
  do {
    use(s); // c4700-warning {{variable 's' is uninitialized when used here}}
    s = n;
  } while (n--);
}
void cond1(int n) {
  int s; // c4700-note {{initialize}}
  while (n-- && get(s)) // c4700-warning {{variable 's' is uninitialized when used here}}
    s = n;
}
void nested(int n) {
  int s; // c4700-note {{initialize}}
  for (int i = 0; i < n; i++)
    for (int j = 0; j < n; j++) {
      use(s); // c4700-warning {{variable 's' is uninitialized when used here}}
      s = i;
    }
}
void guarded(int n) {
  int s; // c4700-note {{initialize}}
  for (int i = 0; i < n; i++)
    if (n > 3) {
      use(s); // c4700-warning {{variable 's' is uninitialized when used here}}
      s = i;
    }
}
void label(int n) {
  int s; // c4700-note {{initialize}}
again:
  if (n) {
    use(s); // c4700-warning {{variable 's' is uninitialized when used here}}
    s = n;
    goto again;
  }
}
void skipped(int n) {
  int s; // c4701-note {{initialize}}
  for (int i = 0; i < n; i++) {
    if (i)
      use(s); // c4701-warning {{variable 's' may be uninitialized when used here}}
    s = i;
  }
}
void before(int n) {
  int s; // c4701-note {{initialize}}
  if (n)
    s = 1;
  for (int i = 0; i < n; i++) {
    use(s); // c4701-warning {{variable 's' may be uninitialized when used here}}
    s = i;
  }
}
void either(int n) {
  int s; // c4701-note {{initialize}}
  for (int i = 0; i < n; i++)
    if (i)
      s = i;
    else
      use(s); // c4701-warning {{variable 's' may be uninitialized when used here}}
}

struct P { int a; int b : 3; int c; int d : 4; int e : 5; };
void rec1(int n) {
  struct P s;
  for (int i = 0; i < n; i++) {
    use(s.a); // c4700-warning {{variable 's' is uninitialized when used here}}
    s.a = i;
  }
}
void rec2(int n) {
  struct P s;
  for (int i = 0; i < n; i++) {
    if (i)
      use(s.a); // c4701-warning {{variable 's' may be uninitialized when used here}}
    s.a = i;
  }
}
void bits1(int n) {
  struct P s;
  for (int i = 0; i < n; i++) {
    use(s.b); // c4700-warning {{variable 's' is uninitialized when used here}}
    s.b = i;
  }
}
void bits2(int n) {
  struct P s;
  for (int i = 0; i < n; i++) {
    if (i)
      use(s.b); // c4701-warning {{variable 's' may be uninitialized when used here}}
    s.b = i;
  }
}
void bits3(int n) {
  struct P s;
  for (int i = 0; i < n; i++) {
    if (n > 3)
      s.b = i;
    use(s.b); // cl is silent
  }
}
// A bit-field counts with the others of its storage unit only.
void bits4(int n) {
  struct P s;
  if (n)
    s.b = 1;
  use(s.d); // c4700-warning {{variable 's' is uninitialized when used here}}
}
void bits5(int n) {
  struct P s;
  if (n)
    s.d = 1;
  use(s.e); // cl is silent
}
void bits6(int n) {
  struct P s;
  s.a = n;
  use(s.b); // c4700-warning {{variable 's' is uninitialized when used here}}
}
