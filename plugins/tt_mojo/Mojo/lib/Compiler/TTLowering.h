#pragma once

#include "llvm/IR/Constants.h"
#include "llvm/IR/Instructions.h"
#include "llvm/IR/Module.h"

namespace tensix {
inline bool marker(llvm::Value *v, llvm::StringRef name) {
  auto *z = llvm::dyn_cast<llvm::ZExtInst>(v);
  auto *call = z ? llvm::dyn_cast<llvm::CallInst>(z->getOperand(0)) : nullptr;
  return call && call->arg_empty() && call->getType()->isIntegerTy(32) &&
         call->getCalledFunction() &&
         call->getCalledFunction()->getName() == name;
}

inline bool globalIndex(llvm::Value *v) {
  using namespace llvm;
  auto *sum = dyn_cast<BinaryOperator>(v);
  if (!sum || sum->getOpcode() != Instruction::Add)
    return false;
  for (unsigned i : {0u, 1u}) {
    auto *prod = dyn_cast<BinaryOperator>(sum->getOperand(i));
    if (!prod || prod->getOpcode() != Instruction::Mul ||
        !marker(sum->getOperand(1 - i), "tt_thread_idx_x"))
      continue;
    for (unsigned j : {0u, 1u})
      if (marker(prod->getOperand(j), "tt_block_idx_x") &&
          marker(prod->getOperand(1 - j), "tt_block_dim_x"))
        return true;
  }
  return false;
}

inline llvm::Value *indexFor(llvm::Function &fn, llvm::BasicBlock *&body,
                             llvm::BasicBlock *&storeBlock) {
  using namespace llvm;
  auto &entry = fn.getEntryBlock();
  auto *br = dyn_cast<CondBrInst>(entry.getTerminator());
  if (!br || (fn.size() != 3 && fn.size() != 5))
    return nullptr;
  auto *cmp = dyn_cast<ICmpInst>(br->getCondition());
  if (!cmp)
    return nullptr;
  auto *n = fn.getArg(fn.arg_size() - 1);
  body = br->getSuccessor(0);
  auto *exit = br->getSuccessor(1);
  if (globalIndex(cmp->getOperand(0))) {
    storeBlock = body;
    if (fn.size() == 5) {
      auto *enter = dyn_cast<UncondBrInst>(body->getTerminator());
      if (!enter)
        return nullptr;
      body = enter->getSuccessor(0);
      auto *back = dyn_cast<CondBrInst>(body->getTerminator());
      if (!back || back->getSuccessor(1) != body)
        return nullptr;
      storeBlock = back->getSuccessor(0);
    }
    auto *end = dyn_cast<UncondBrInst>(storeBlock->getTerminator());
    if (!end || end->getSuccessor(0) != exit ||
        !isa<ReturnInst>(exit->getTerminator()) ||
        (cmp->getPredicate() != ICmpInst::ICMP_SLT &&
         cmp->getPredicate() != ICmpInst::ICMP_ULT))
      return nullptr;
    Value *limit = cmp->getOperand(1);
    if (auto *ext = dyn_cast<SExtInst>(limit))
      limit = ext->getOperand(0);
    return limit == n ? cmp->getOperand(0) : nullptr;
  }

  // for i in range(Int(n)): skip if n < 1, start at 0, stop at i+1 == n.
  if (fn.size() != 3)
    return nullptr;
  std::swap(body, exit);
  storeBlock = body;
  auto *one = dyn_cast<ConstantInt>(cmp->getOperand(1));
  auto *back = dyn_cast<CondBrInst>(body->getTerminator());
  if (!isa<ReturnInst>(exit->getTerminator()) ||
      cmp->getPredicate() != ICmpInst::ICMP_SLT || cmp->getOperand(0) != n ||
      !one || !one->isOne() || !back || back->getSuccessor(0) != exit ||
      back->getSuccessor(1) != body)
    return nullptr;
  auto *done = dyn_cast<ICmpInst>(back->getCondition());
  if (!done || done->getPredicate() != ICmpInst::ICMP_EQ)
    return nullptr;
  Value *limit = done->getOperand(1);
  if (auto *ext = dyn_cast<ZExtInst>(limit))
    limit = ext->getOperand(0);
  auto *step = dyn_cast<BinaryOperator>(done->getOperand(0));
  if (limit != n || !step || step->getOpcode() != Instruction::Add)
    return nullptr;
  auto *idx = dyn_cast<PHINode>(step->getOperand(0));
  auto *inc = dyn_cast<ConstantInt>(step->getOperand(1));
  if (!idx || idx->getParent() != body || !inc || !inc->isOne() ||
      idx->getIncomingValueForBlock(body) != step)
    return nullptr;
  auto *start = dyn_cast<ConstantInt>(idx->getIncomingValueForBlock(&entry));
  return start && start->isZero() ? idx : nullptr;
}
} // namespace tensix
