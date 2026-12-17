// REQUIRES: x86-registered-target
// RUN: %clang_cc1 %s -triple i686-pc-windows-msvc -fasm-blocks -emit-llvm -o - | FileCheck %s
// RUN: %clang_cc1 %s -triple i686-pc-windows-msvc -fasm-blocks -emit-obj -o %t.obj
// RUN: llvm-objdump -dr --no-show-raw-insn %t.obj | FileCheck %s --check-prefix=OBJ

// The immediate of a push is an input of the statement, not an output (push
// may store): 'push offset var' crashed, and 'push offset func' was matched
// as a 16-bit push, which COFF cannot relocate.

char str[] = "x";
int callee(const char *);

// CHECK-LABEL: define dso_local void @pushes()
// CHECK: call void asm sideeffect inteldialect "push $0\0A\09{{.*}}", "i,{{[^"]*}}"(ptr @str, ptr elementtype
// OBJ-LABEL: <_pushes>:
// OBJ:      pushl $0x0
// OBJ-NEXT: IMAGE_REL_I386_DIR32 _str
// OBJ:      calll
// OBJ-NEXT: IMAGE_REL_I386_REL32 _callee
void pushes(void) {
  __asm {
    push offset str
    call callee
    add esp, 4
  }
}

// OBJ-LABEL: <_push_func>:
// OBJ:      pushl $0x0
// OBJ-NEXT: IMAGE_REL_I386_DIR32 _callee
// OBJ-NEXT: popl %eax
void push_func(void) {
  __asm {
    push offset callee
    pop eax
  }
}

// The address of a function is its symbol, not the name in the source: the
// object referred to 'callee'.
// CHECK-LABEL: define dso_local void @mov_func()
// CHECK: "mov eax, $0", "i,{{[^"]*}}"(ptr @callee)
// OBJ-LABEL: <_mov_func>:
// OBJ:      movl $0x0, %eax
// OBJ-NEXT: IMAGE_REL_I386_DIR32 _callee
void mov_func(void) {
  __asm mov eax, offset callee
}
