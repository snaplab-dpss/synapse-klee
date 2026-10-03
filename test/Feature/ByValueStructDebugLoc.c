// RUN: %clang %s -emit-llvm %O0opt -g -c -o %t.bc
// RUN: rm -rf %t.klee-out
// RUN: %klee --output-dir=%t.klee-out --libc=uclibc --exit-on-error %t.bc 2>&1 | FileCheck %s

// clang spills a struct passed by value with a memcpy that has no debug
// location; once KLEE lowers it to a call of libc's memcpy, the module must
// still verify.
// CHECK-NOT: Broken module found
// CHECK: KLEE: done: completed paths = 1

#include "klee/klee.h"

struct mac {
  unsigned char b[6];
};

static unsigned char first(struct mac m) { return m.b[0]; }

int main(void) {
  struct mac m;
  klee_make_symbolic(&m, sizeof m, "m");
  return first(m) == 7;
}
