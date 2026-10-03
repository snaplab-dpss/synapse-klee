//===-- CallTracing.cpp ---------------------------------------------------===//
//
//                     The KLEE Symbolic Virtual Machine
//
// This file is distributed under the University of Illinois Open Source
// License. See LICENSE.TXT for details.
//
//===----------------------------------------------------------------------===//

#include "klee/Core/CallTracing.h"

#include "Context.h"
#include "ExecutionState.h"
#include "Memory.h"

#include "klee/Expr/Constraints.h"
#include "klee/Expr/ExprBuilder.h"
#include "klee/Expr/ExprPPrinter.h"
#include "klee/Module/KInstruction.h"
#include "klee/Module/KModule.h"

#include "llvm/IR/Function.h"
#include "llvm/IR/Instruction.h"

#include <cassert>

using namespace klee;

CallArg *CallInfo::getCallArgPtr(ref<Expr> ptr) {
  for (CallArg &arg : args) {
    if (arg.isPtr && arg.expr->compare(*ptr) == 0)
      return &arg;
  }
  return nullptr;
}

namespace {

uint64_t pointerValue(ref<Expr> ptr) {
  assert(isa<ConstantExpr>(ptr) && "traced pointers must be concrete");
  return cast<ConstantExpr>(ptr)->getZExtValue();
}

void setTracingDirection(FieldDescr &descr, bool traceIn, bool traceOut) {
  descr.doTraceValueIn = traceIn;
  descr.doTraceValueOut = traceOut;
}

} // namespace

ref<Expr> ExecutionState::readMemoryChunk(uint64_t address,
                                          Expr::Width width) const {
  ObjectPair op;
  bool success = addressSpace.resolveOne(
      ConstantExpr::create(address, Context::get().getPointerWidth()), op);
  assert(success && "no object at a traced address");
  assert(0 < width && "cannot read a zero-length value");
  const MemoryObject *mo = op.first;
  return op.second->read(address - mo->address, width);
}

void ExecutionState::traceRet() {
  llvm::Function *f = stack.back().kf->function;
  if (callPath.empty() || callPath.back().returned || callPath.back().f != f) {
    callPath.emplace_back();
    CallInfo &call = callPath.back();
    call.f = f;
    call.callPlace = stack.back().caller->inst->getDebugLoc();
  }
}

void ExecutionState::traceArgValue(ref<Expr> val, const std::string &name) {
  traceRet();
  callPath.back().args.emplace_back();
  CallArg &arg = callPath.back().args.back();
  arg.expr = val;
  arg.name = name;
}

void ExecutionState::traceArgPtr(ref<Expr> ptr, Expr::Width width,
                                 const std::string &name,
                                 const std::string &type, bool traceIn,
                                 bool traceOut) {
  traceArgValue(ptr, name);
  CallArg &arg = callPath.back().args.back();
  arg.isPtr = true;
  arg.pointee.width = width;
  arg.pointee.type = type;
  setTracingDirection(arg.pointee, traceIn, traceOut);
  if (traceIn)
    arg.pointee.inVal = readMemoryChunk(pointerValue(ptr), width);
}

CallArg &ExecutionState::tracedArgPtr(ref<Expr> ptr) {
  assert(!callPath.empty() && callPath.back().f == stack.back().kf->function &&
         "trace the function first to trace a field of its arguments");
  CallArg *arg = callPath.back().getCallArgPtr(ptr);
  assert(arg && "trace the pointer argument first to trace one of its fields");
  assert(arg->pointee.width > 0 && "cannot fit a field into zero bytes");
  return *arg;
}

FieldDescr ExecutionState::traceField(uint64_t address, Expr::Width width,
                                      const std::string &name, bool traceIn,
                                      bool traceOut) const {
  FieldDescr descr;
  descr.width = width;
  descr.name = name;
  setTracingDirection(descr, traceIn, traceOut);
  if (traceIn)
    descr.inVal = readMemoryChunk(address, width);
  return descr;
}

void ExecutionState::traceArgPtrField(ref<Expr> ptr, int offset,
                                      Expr::Width width,
                                      const std::string &name, bool traceIn,
                                      bool traceOut) {
  CallArg &arg = tracedArgPtr(ptr);
  assert((arg.pointee.doTraceValueIn || !traceIn) &&
         (arg.pointee.doTraceValueOut || !traceOut) &&
         "trace the whole pointee to trace one of its fields");
  assert(arg.pointee.fields.count(offset) == 0 && "conflicting field");
  arg.pointee.fields[offset] =
      traceField(pointerValue(ptr) + offset, width, name, traceIn, traceOut);
}

void ExecutionState::traceArgPtrFieldArr(ref<Expr> ptr, int offset,
                                         Expr::Width elemWidth, int count,
                                         const std::string &name, bool traceIn,
                                         bool traceOut) {
  if (count == 0)
    return traceArgPtrField(ptr, offset, elemWidth, name, traceIn, traceOut);
  traceArgPtrField(ptr, offset, elemWidth * count, name, traceIn, traceOut);
  for (int i = 0; i < count; ++i) {
    // Widths are in bits, offsets in bytes.
    traceArgPtrNestedField(ptr, offset, i * elemWidth / 8, elemWidth,
                           std::to_string(i), traceIn, traceOut);
  }
}

void ExecutionState::traceArgPtrNestedField(ref<Expr> ptr, int baseOffset,
                                            int offset, Expr::Width width,
                                            const std::string &name,
                                            bool traceIn, bool traceOut) {
  CallArg &arg = tracedArgPtr(ptr);
  assert((arg.pointee.doTraceValueIn || !traceIn) &&
         (arg.pointee.doTraceValueOut || !traceOut) &&
         "trace the whole pointee to trace one of its fields");
  assert(arg.pointee.fields.count(baseOffset) != 0 &&
         "trace the enclosing field first");
  FieldDescr &base = arg.pointee.fields[baseOffset];
  assert(base.fields.count(offset) == 0 && "conflicting field");
  base.fields[offset] = traceField(pointerValue(ptr) + baseOffset + offset,
                                   width, name, traceIn, traceOut);
}

void ExecutionState::traceArgPtrNestedFieldArr(ref<Expr> ptr, int baseOffset,
                                               int offset,
                                               Expr::Width elemWidth, int count,
                                               const std::string &name,
                                               bool traceIn, bool traceOut) {
  if (count == 0)
    return traceArgPtrNestedField(ptr, baseOffset, offset, elemWidth, name,
                                  traceIn, traceOut);
  traceArgPtrNestedField(ptr, baseOffset, offset, elemWidth * count, name,
                         traceIn, traceOut);
  CallArg &arg = tracedArgPtr(ptr);
  FieldDescr &array = arg.pointee.fields[baseOffset].fields[offset];
  for (int i = 0; i < count; ++i) {
    const int elemOffset = i * elemWidth / 8;
    assert(array.fields.count(elemOffset) == 0 && "conflicting field");
    array.fields[elemOffset] =
        traceField(pointerValue(ptr) + baseOffset + offset + elemOffset,
                   elemWidth, std::to_string(i), traceIn, traceOut);
  }
}

CallExtraPtr &ExecutionState::tracedExtraPtr(uint64_t ptr) {
  assert(!callPath.empty() && callPath.back().f == stack.back().kf->function &&
         "trace the function first to trace a field of its extra pointers");
  auto found = callPath.back().extraPtrs.find(ptr);
  assert(found != callPath.back().extraPtrs.end() &&
         "trace the extra pointer first to trace one of its fields");
  assert(found->second.pointee.width > 0 &&
         "cannot fit a field into zero bytes");
  return found->second;
}

void ExecutionState::traceExtraPtr(uint64_t ptr, Expr::Width width,
                                   const std::string &name,
                                   const std::string &type, bool traceIn,
                                   bool traceOut) {
  traceRet();
  CallExtraPtr &extra = callPath.back().extraPtrs[ptr];
  extra.ptr = ptr;
  extra.name = name;
  extra.pointee.width = width;
  extra.pointee.type = type;
  setTracingDirection(extra.pointee, traceIn, traceOut);
  if (traceIn) {
    extra.pointee.inVal = ConstraintManager::simplifyExpr(
        constraints, readMemoryChunk(ptr, width));
  }
}

void ExecutionState::traceExtraPtrField(uint64_t ptr, int offset,
                                        Expr::Width width,
                                        const std::string &name, bool traceIn,
                                        bool traceOut) {
  CallExtraPtr &extra = tracedExtraPtr(ptr);
  assert(extra.pointee.fields.count(offset) == 0 && "conflicting field");
  extra.pointee.fields[offset] =
      traceField(ptr + offset, width, name, traceIn, traceOut);
}

void ExecutionState::traceExtraPtrFieldArr(uint64_t ptr, int offset,
                                           Expr::Width elemWidth, int count,
                                           const std::string &name,
                                           bool traceIn, bool traceOut) {
  if (count == 0)
    return traceExtraPtrField(ptr, offset, elemWidth, name, traceIn, traceOut);
  traceExtraPtrField(ptr, offset, elemWidth * count, name, traceIn, traceOut);
  for (int i = 0; i < count; ++i) {
    traceExtraPtrNestedField(ptr, offset, i * elemWidth / 8, elemWidth,
                             std::to_string(i), traceIn, traceOut);
  }
}

void ExecutionState::traceExtraPtrNestedField(uint64_t ptr, int baseOffset,
                                              int offset, Expr::Width width,
                                              const std::string &name,
                                              bool traceIn, bool traceOut) {
  CallExtraPtr &extra = tracedExtraPtr(ptr);
  assert(extra.pointee.fields.count(baseOffset) != 0 &&
         "trace the enclosing field first");
  FieldDescr &base = extra.pointee.fields[baseOffset];
  assert(base.fields.count(offset) == 0 && "conflicting field");
  base.fields[offset] =
      traceField(ptr + baseOffset + offset, width, name, traceIn, traceOut);
}

void ExecutionState::traceExtraPtrNestedFieldArr(uint64_t ptr, int baseOffset,
                                                 int offset,
                                                 Expr::Width elemWidth,
                                                 int count,
                                                 const std::string &name,
                                                 bool traceIn, bool traceOut) {
  if (count == 0)
    return traceExtraPtrNestedField(ptr, baseOffset, offset, elemWidth, name,
                                    traceIn, traceOut);
  traceExtraPtrNestedField(ptr, baseOffset, offset, elemWidth * count, name,
                           traceIn, traceOut);
  CallExtraPtr &extra = tracedExtraPtr(ptr);
  FieldDescr &array = extra.pointee.fields[baseOffset].fields[offset];
  for (int i = 0; i < count; ++i) {
    const int elemOffset = i * elemWidth / 8;
    assert(array.fields.count(elemOffset) == 0 && "conflicting field");
    array.fields[elemOffset] =
        traceField(ptr + baseOffset + offset + elemOffset, elemWidth,
                   std::to_string(i), traceIn, traceOut);
  }
}

void ExecutionState::readFieldsOut(std::map<int, FieldDescr> &fields,
                                   uint64_t base) const {
  for (auto &[offset, field] : fields) {
    if (field.doTraceValueOut)
      field.outVal = readMemoryChunk(base + offset, field.width);
    readFieldsOut(field.fields, base + offset);
  }
}

void ExecutionState::finishTracedCall(bool isVoidReturn, ref<Expr> result) {
  CallInfo &call = callPath.back();
  assert(!call.returned);

  if (!isVoidReturn) {
    call.ret.expr = result;
    call.ret.isPtr = call.f->getReturnType()->isPointerTy();
  }

  for (CallArg &arg : call.args) {
    if (arg.isPtr && arg.pointee.doTraceValueOut) {
      const uint64_t base = pointerValue(arg.expr);
      arg.pointee.outVal = readMemoryChunk(base, arg.pointee.width);
      readFieldsOut(arg.pointee.fields, base);
    }
  }

  for (auto &[ptr, extra] : call.extraPtrs) {
    if (extra.pointee.doTraceValueOut) {
      extra.pointee.outVal = ConstraintManager::simplifyExpr(
          constraints, readMemoryChunk(ptr, extra.pointee.width));
    }
    readFieldsOut(extra.pointee.fields, ptr);
  }

  call.returned = true;
}

/* The call path file: a kQuery (its values are every traced expression, in
   call order: for each call its arguments, each pointee's in and out value,
   each extra pointer's in and out value, then the return value), one line
   per call, and the constraints. The reader of these files relies on the
   values being in exactly this order. */

namespace {

void dumpFieldsIn(const std::map<int, FieldDescr> &fields,
                  llvm::raw_ostream &os) {
  for (const auto &[offset, field] : fields) {
    os << "[" << field.name;
    if (field.doTraceValueIn || field.doTraceValueOut) {
      if (field.doTraceValueIn)
        os << *field.inVal;
      os << "->";
      if (field.doTraceValueOut)
        os << *field.outVal;
      os << "]";
    } else {
      os << "(...)]";
    }
  }
}

void dumpCallInfo(const CallInfo &call, llvm::raw_ostream &os) {
  assert(call.returned && "dumping a call that has not returned");
  os << call.callPlace.getLine() << ":" << call.f->getName() << "(";
  for (auto arg = call.args.begin(); arg != call.args.end(); ++arg) {
    os << arg->name << ":" << *arg->expr;
    if (arg->isPtr) {
      os << "&";
      if (arg->pointee.doTraceValueIn || arg->pointee.doTraceValueOut) {
        os << "[";
        if (arg->pointee.doTraceValueIn)
          os << *arg->pointee.inVal;
        os << "->";
        if (arg->pointee.doTraceValueOut)
          os << *arg->pointee.outVal;
        os << "]";
        dumpFieldsIn(arg->pointee.fields, os);
      } else {
        os << "[...]";
      }
    }
    if (arg + 1 != call.args.end())
      os << ",";
  }
  os << ") -> ";
  if (call.ret.expr.isNull()) {
    os << "[]";
  } else {
    os << *call.ret.expr;
    if (call.ret.isPtr)
      os << "&[...]";
  }
  os << "\n";
  for (const auto &[ptr, extra] : call.extraPtrs) {
    os << "extra: " << extra.name << "&" << extra.ptr << " = &[";
    if (extra.pointee.doTraceValueIn)
      os << extra.pointee.inVal;
    else
      os << "(...)";
    if (extra.pointee.doTraceValueOut)
      os << " -> " << extra.pointee.outVal;
    else
      os << "-> (...)";
    os << "]\n";
  }
}

} // namespace

void klee::dumpCallPath(const ExecutionState &state, llvm::raw_ostream &os) {
  std::vector<ref<Expr>> values;
  for (const CallInfo &call : state.callPath) {
    for (const CallArg &arg : call.args) {
      values.push_back(arg.expr);
      if (arg.isPtr) {
        if (arg.pointee.doTraceValueIn)
          values.push_back(arg.pointee.inVal);
        if (arg.pointee.doTraceValueOut)
          values.push_back(arg.pointee.outVal);
      }
    }
    for (const auto &[ptr, extra] : call.extraPtrs) {
      if (extra.pointee.doTraceValueIn)
        values.push_back(extra.pointee.inVal);
      if (extra.pointee.doTraceValueOut)
        values.push_back(extra.pointee.outVal);
    }
    if (!call.ret.expr.isNull())
      values.push_back(call.ret.expr);
  }

  std::unique_ptr<ExprBuilder> builder(createDefaultExprBuilder());
  os << ";;-- kQuery --\n";
  ExprPPrinter::printQuery(os, state.constraints, builder->False(),
                           values.data(), values.data() + values.size(),
                           nullptr, nullptr, true);

  os << ";;-- Calls --\n";
  for (const CallInfo &call : state.callPath)
    dumpCallInfo(call, os);

  os << ";;-- Constraints --\n";
  for (const ref<Expr> &constraint : state.constraints)
    os << *constraint << "\n";
}
