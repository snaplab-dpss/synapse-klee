// RUN: %clang %s -emit-llvm -g -c -o %t.bc
// RUN: rm -rf %t.klee-out
// RUN: %klee --output-dir=%t.klee-out --dump-call-traces %t.bc 2> %t.log
// RUN: FileCheck %s < %t.klee-out/test000001.call_path
// RUN: FileCheck --check-prefix=STATS %s < %t.log

#include "klee/klee.h"

// A traced path that ends in klee_silent_exit is still a complete path and
// gets its call path (an untraced one keeps silent).
int fail(int code) {
  klee_trace_ret();
  klee_trace_param_i32(code, "code");
  return code;
}

int main(void) {
  if (klee_int("x"))
    klee_silent_exit(1);
  int code = fail(2);
  // CHECK: ;;-- Calls --
  // CHECK-NEXT: {{[0-9]+}}:fail(code:2) -> 2
  // STATS: completed paths = 1
  klee_silent_exit(code);
}
