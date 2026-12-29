#pragma once

#include "TTKernelBuilder.h"
#include "TTLowering.h"
#include "llvm/IR/Instructions.h"
#include "llvm/IR/Module.h"
#include "llvm/IR/PatternMatch.h"

namespace tensix {

inline llvm::Argument *streamArgument(llvm::Value *ptr, llvm::Value *idx) {
  auto *gep = llvm::dyn_cast<llvm::GetElementPtrInst>(ptr);
  if (!gep || gep->getNumIndices() != 1 || gep->getAddressSpace() != 0 ||
      gep->getOperand(1) != idx)
    return nullptr;

  const auto &layout = gep->getModule()->getDataLayout();
  if (layout.getTypeAllocSize(gep->getSourceElementType()) != sizeof(float))
    return nullptr;
  return llvm::dyn_cast<llvm::Argument>(gep->getPointerOperand());
}

// Recognize C[tid] = sum_k A[(tid & ~31) + k] * B[k * 32 + (tid & 31)].
inline bool matchMatmul(llvm::BinaryOperator *sum, llvm::BasicBlock *loop,
                        llvm::Value *idx, llvm::Argument **args) {
  using namespace llvm;
  using namespace llvm::PatternMatch;
  auto *before =
      cast<CondBrInst>(loop->getParent()->getEntryBlock().getTerminator())
          ->getSuccessor(0);
  auto *done = dyn_cast<ICmpInst>(
      cast<CondBrInst>(loop->getTerminator())->getCondition());
  PHINode *k, *acc;
  Value *lhs, *rhs;
  if (!done || done->getPredicate() != ICmpInst::ICMP_EQ ||
      !match(done->getOperand(1), m_SpecificInt(32)) ||
      !match(done->getOperand(0), m_Add(m_Phi(k), m_One())) ||
      !match(sum, m_c_FAdd(m_Phi(acc),
                           m_FMul(m_Load(m_Value(lhs)), m_Load(m_Value(rhs))))))
    return false;
  if (k->getParent() != loop || acc->getParent() != loop ||
      !match(k->getIncomingValueForBlock(before), m_Zero()) ||
      !match(acc->getIncomingValueForBlock(before), m_Zero()) ||
      k->getIncomingValueForBlock(loop) != done->getOperand(0) ||
      acc->getIncomingValueForBlock(loop) != sum)
    return false;

  // LLVM indexes A in elements and advances B by 128 bytes per row.
  auto *a = dyn_cast<GetElementPtrInst>(lhs);
  auto *b = dyn_cast<GetElementPtrInst>(rhs);
  if (!a || !b || a->getNumIndices() != 1 || b->getNumIndices() != 1 ||
      a->getOperand(1) != k || !b->getSourceElementType()->isIntegerTy(8) ||
      !match(b->getOperand(1), m_Shl(m_Specific(k), m_SpecificInt(7))))
    return false;
  const auto &layout = loop->getModule()->getDataLayout();
  if (layout.getTypeAllocSize(a->getSourceElementType()) != sizeof(float))
    return false;
  auto *row = dyn_cast<GetElementPtrInst>(a->getPointerOperand());
  auto *col = dyn_cast<GetElementPtrInst>(b->getPointerOperand());
  if (!row || !col || row->getNumIndices() != 1 || col->getNumIndices() != 1 ||
      !match(row->getOperand(1),
             m_And(m_Specific(idx), m_SpecificInt(~uint64_t(31)))) ||
      !match(col->getOperand(1), m_And(m_Specific(idx), m_SpecificInt(31))))
    return false;
  args[0] = streamArgument(row, row->getOperand(1));
  args[1] = streamArgument(col, col->getOperand(1));
  return args[0] && args[1];
}

inline const char *lower(llvm::Function &fn, Bundle &bundle) {
  using namespace llvm;
  if ((fn.arg_size() != 3 && fn.arg_size() != 4) ||
      !fn.getReturnType()->isVoidTy())
    return "expected one or two inputs, an output and n";
  bundle.inputs = fn.arg_size() - 2;
  for (unsigned i = 0; i <= bundle.inputs; ++i)
    if (!fn.getArg(i)->getType()->isPointerTy() || fn.getArg(i)->hasByValAttr())
      return "expected flat pointer arguments";
  auto *limitType = fn.getArg(bundle.inputs + 1)->getType();
  if (!limitType->isIntegerTy(32) && !limitType->isIntegerTy(64))
    return "expected a 32- or 64-bit element count";

  for (const auto &global : fn.getParent()->globals()) {
    if (!global.isConstant() && !global.use_empty())
      return "shared memory and mutable device globals are unsupported";
  }

  BasicBlock *body = nullptr;
  BasicBlock *storeBlock = nullptr;
  auto *idx = indexFor(fn, body, storeBlock);
  if (!idx)
    return "expected global_idx.x < n or a unit-stride loop from zero to n";

  StoreInst *out = nullptr;
  unsigned loads = 0;
  for (auto &block : fn) {
    for (auto &inst : block) {
      if (inst.isAtomic())
        return "atomics are unsupported";
      if (auto *call = dyn_cast<CallInst>(&inst)) {
        auto *callee = call->getCalledFunction();
        if (callee && (callee->getName() == "tt_thread_idx_x" ||
                       callee->getName() == "tt_block_idx_x" ||
                       callee->getName() == "tt_block_dim_x"))
          continue;
        return "calls, barriers and warp operations are unsupported";
      }
      if (auto *load = dyn_cast<LoadInst>(&inst)) {
        if (&block != body || !load->isSimple() || out)
          return "loads must be guarded, non-atomic and before the store";
        ++loads;
      } else if (auto *store = dyn_cast<StoreInst>(&inst)) {
        if (&block != storeBlock || !store->isSimple() || out)
          return "expected one guarded non-atomic store";
        out = store;
      } else if (inst.mayReadOrWriteMemory() || isa<AllocaInst>(inst) ||
                 (!inst.isTerminator() && inst.mayHaveSideEffects()))
        return "unsupported memory, atomic or synchronization operation";
    }
  }
  if (!out || loads != bundle.inputs ||
      !out->getValueOperand()->getType()->isFloatTy())
    return "expected one Float32 load per input and one Float32 store";
  Dataflow flow{};
  Argument *args[2]{};
  auto *op = dyn_cast<BinaryOperator>(out->getValueOperand());
  if (bundle.inputs == 1) {
    auto *select = dyn_cast<SelectInst>(out->getValueOperand());
    if (!select || body != storeBlock)
      return "expected a guarded ReLU";
    auto *x = dyn_cast<LoadInst>(select->getTrueValue());
    auto *cmp = dyn_cast<FCmpInst>(select->getCondition());
    auto *zero = dyn_cast<ConstantFP>(select->getFalseValue());
    if (!x || !zero || !zero->isExactlyValue(0.0) || !cmp ||
        cmp->getPredicate() != FCmpInst::FCMP_OGT || cmp->getOperand(0) != x ||
        cmp->getOperand(1) != zero)
      return "expected x > 0 ? x : 0";
    args[0] = streamArgument(x->getPointerOperand(), idx);
    flow.op = "relu";
  } else if (!op) {
    return "expected a Float32 binary expression";
  } else if (body != storeBlock) {
    if (!matchMatmul(op, body, idx, args))
      return "expected a 32x32 Float32 matrix product";
    bundle.matmul = true;
  } else {
    switch (op->getOpcode()) {
    case Instruction::FAdd:
      flow.op = "add";
      break;
    case Instruction::FSub:
      flow.op = "sub";
      break;
    case Instruction::FMul:
      flow.op = "mul";
      break;
    default:
      return "unsupported Float32 operation";
    }

    for (unsigned i = 0; i < 2; ++i) {
      auto *load = dyn_cast<LoadInst>(op->getOperand(i));
      if (load)
        args[i] = streamArgument(load->getPointerOperand(), idx);
    }
  }

  auto *dst = streamArgument(out->getPointerOperand(), idx);
  if (!dst)
    return "expected a flat indexed store";
  flow.result = {dst->getArgNo(), 16};
  for (unsigned i = 0; i < bundle.inputs; ++i) {
    auto *src = args[i];
    if (!src || src == dst)
      return "expected distinct input and output streams at the same index";
    unsigned arg = src->getArgNo();
    unsigned cb = arg < flow.result.arg ? arg : arg - 1;
    if (i == 0)
      flow.lhs = {arg, cb};
    else
      flow.rhs = {arg, cb};
  }
  if (bundle.inputs == 2 && flow.lhs.arg == flow.rhs.arg)
    return "expected two distinct input streams";

  bundle.name = fn.getName().str();
  bundle.boundBytes = limitType->isIntegerTy(32) ? 4 : 8;
  emitKernels(flow, bundle);
  return nullptr;
}
} // namespace tensix
