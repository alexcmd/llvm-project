// B13: cl /Zc:forScope- (clang-cl passes -fms-old-for-scope), as cl 14.51
// behaves: a variable of a for-init-statement stays visible after the loop,
// unless its type is a class with a destructor. A declaration of the same
// scope wins over it (also one after the loop), it wins over declarations of
// outer scopes; C4288 with two notes where they meet.
// RUN: %clang_cc1 -std=c++14 -fms-compatibility -fms-old-for-scope -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++14 -fms-compatibility -fsyntax-only -verify=std %s

int after() {
  for (int loopVar = 0; loopVar < 3; ++loopVar) {
  }
  return loopVar; // std-error {{use of undeclared identifier 'loopVar'}}
}

int outerWins() {
  long same = 5; // expected-note {{definition of 'same' used}}
  for (int same = 0; same < 3; ++same) { // expected-note {{definition of 'same' ignored}}
  }
  long *p = &same; // expected-warning {{nonstandard extension used: 'same': loop control variable declared in the for-loop is used outside the for-loop scope; it conflicts with the declaration in the outer scope}}
  return (int)*p;
}

int laterWins() {
  for (int later = 0; later < 2; ++later) { // expected-note {{definition of 'later' ignored}}
  }
  long later = 9; // expected-note {{definition of 'later' used}}
  long *p = &later; // expected-warning {{loop control variable declared in the for-loop}}
  return (int)*p;
}

int globalName; // expected-note {{definition of 'globalName' ignored}}
int loopWinsOverGlobal() {
  for (long globalName = 0; globalName < 2; ++globalName) { // expected-note {{definition of 'globalName' used}}
  }
  long *p = &globalName; // expected-warning {{loop control variable declared in the for-loop}} std-error {{cannot initialize a variable of type 'long *' with an rvalue of type 'int *'}}
  return (int)*p;
}

int loopWinsOverOuterBlock() {
  long blockName = 5; // expected-note {{definition of 'blockName' ignored}}
  {
    for (int blockName = 0; blockName < 3; ++blockName) { // expected-note {{definition of 'blockName' used}}
    }
    int *p = &blockName; // expected-warning {{loop control variable declared in the for-loop}} std-error {{cannot initialize a variable of type 'int *' with an rvalue of type 'long *'}}
    return *p;
  }
}

int twoLoops() {
  for (int twice = 0; twice < 2; ++twice) {
  }
  for (long twice = 7; twice < 8; ++twice) {
  }
  long *p = &twice; // std-error {{use of undeclared identifier 'twice'}}
  return (int)*p;
}

struct WithDtor { int v; ~WithDtor(); };
struct WithCtor { int v; WithCtor(int x) : v(x) {} };

int dtorNotKept() {
  for (WithDtor dtorObj = {}; dtorObj.v < 1; ++dtorObj.v) {
  }
  return dtorObj.v; // expected-error {{use of undeclared identifier 'dtorObj'}} std-error {{use of undeclared identifier 'dtorObj'}}
}

int othersKept() {
  for (WithDtor dtorArray[1] = {}; ; ) {
    break;
  }
  for (WithCtor ctorObj(1), *ctorPtr = &ctorObj; ; ) {
    break;
  }
  return dtorArray[0].v + ctorObj.v + ctorPtr->v; // std-error {{use of undeclared identifier 'dtorArray'}} std-error {{use of undeclared identifier 'ctorObj'}} std-error {{use of undeclared identifier 'ctorPtr'}}
}

int rangeFor() {
  int arr[2] = {1, 2};
  for (int elemValue : arr)
    (void)elemValue;
  return elemValue; // expected-error {{use of undeclared identifier 'elemValue'}} std-error {{use of undeclared identifier 'elemValue'}}
}
