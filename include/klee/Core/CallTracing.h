//===-- CallTracing.h -------------------------------------------*- C++ -*-===//
//
//                     The KLEE Symbolic Virtual Machine
//
// This file is distributed under the University of Illinois Open Source
// License. See LICENSE.TXT for details.
//
//===----------------------------------------------------------------------===//
//
// The record of one traced call: what the klee_trace_* intrinsics collect
// about a function invocation (its arguments, the memory they point to, extra
// memory it reads or writes, and its return value). A path's calls, in order,
// are its call path, which the klee tool writes out per completed path
// (--dump-call-traces) with dumpCallPath.
//
//===----------------------------------------------------------------------===//

#ifndef KLEE_CALLTRACING_H
#define KLEE_CALLTRACING_H

#include "klee/Expr/Expr.h"

#include "llvm/IR/DebugLoc.h"
#include "llvm/Support/raw_ostream.h"

#include <map>
#include <string>
#include <vector>

namespace llvm {
class Function;
}

namespace klee {
class ExecutionState;

/// A traced memory chunk: a pointee, or a field of one (recursively).
struct FieldDescr {
  Expr::Width width = 0;
  std::string type;
  std::string name;
  bool doTraceValueIn = false;
  bool doTraceValueOut = false;
  ref<Expr> inVal;  // Read when the call is traced (at the call's entry)
  ref<Expr> outVal; // Read when the traced function returns
  std::map<int, FieldDescr> fields; // By offset in bytes
};

struct CallArg {
  ref<Expr> expr;
  bool isPtr = false;
  std::string name;
  FieldDescr pointee;
};

struct RetVal {
  ref<Expr> expr; // Null for a void function
  bool isPtr = false;
};

/// Memory the call reads or writes that is not reachable from its arguments.
struct CallExtraPtr {
  size_t ptr = 0;
  std::string name;
  FieldDescr pointee;
};

struct CallInfo {
  llvm::Function *f = nullptr;
  std::vector<CallArg> args;
  std::map<size_t, CallExtraPtr> extraPtrs;
  RetVal ret;
  bool returned = false;
  llvm::DebugLoc callPlace;

  /// The argument that is the pointer `ptr`, if one was traced.
  CallArg *getCallArgPtr(ref<Expr> ptr);
};

/// Writes the state's call path: a kQuery of the path's constraints whose
/// values are every traced expression in call order, the calls themselves,
/// and the constraints again in plain form.
void dumpCallPath(const ExecutionState &state, llvm::raw_ostream &os);

} // namespace klee

#endif /* KLEE_CALLTRACING_H */
