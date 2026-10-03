// RUN: %clang %s -emit-llvm -g -c -o %t.bc
// RUN: rm -rf %t.klee-out
// RUN: %klee --output-dir=%t.klee-out --dump-call-traces --pc-all-const-widths %t.bc
// RUN: FileCheck %s < %t.klee-out/test000001.call_path

#include "klee/klee.h"

struct pair {
  int first;
  int second;
};

static int extra;

// A traced function: a value, a pointer read and written, a field of it, an
// extra pointer it writes, and a symbolic return value.
int touch(int x, struct pair *p) {
  klee_trace_ret();
  klee_trace_param_i32(x, "x");
  klee_trace_param_ptr(p, sizeof(struct pair), "p");
  klee_trace_param_ptr_field_directed(p, 0, sizeof(int), "first", TD_BOTH);
  klee_trace_extra_ptr(&extra, sizeof(extra), "extra", "int", TD_OUT);

  p->first = x + p->second;
  extra = 7;
  return klee_int("result");
}

int main(void) {
  struct pair p = {1, 2};
  int r = touch(3, &p);
  // The call's values, in the kQuery: x, p, p's value in and out, extra's
  // value out, the result; then the call line.
  // CHECK: array result[4] : w32 -> w8 = symbolic
  // CHECK: (query [] false [(w32 3)
  // CHECK: ;;-- Calls --
  // CHECK-NEXT: {{[0-9]+}}:touch(x:(w32 3),p:(w64 {{[0-9]+}})&[(w64 8589934593)->(w64 8589934597)][first(w32 1)->(w32 5)]) -> (ReadLSB w32 (w32 0) result)
  // CHECK-NEXT: extra: extra&{{[0-9]+}} = &[(...) -> (w32 7)]
  // CHECK: ;;-- Constraints --
  return r;
}
