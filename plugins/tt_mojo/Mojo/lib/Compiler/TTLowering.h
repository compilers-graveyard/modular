#pragma once

#include "llvm/ADT/StringMap.h"
#include "llvm/Analysis/AssumptionCache.h"
#include "llvm/Analysis/IVDescriptors.h"
#include "llvm/Analysis/LoopInfo.h"
#include "llvm/Analysis/ScalarEvolutionExpressions.h"
#include "llvm/Analysis/TargetLibraryInfo.h"
#include "llvm/Analysis/ValueTracking.h"
#include "llvm/IR/ConstantRange.h"
#include "llvm/IR/Dominators.h"
#include "llvm/IR/InstIterator.h"
#include "llvm/IR/PatternMatch.h"

namespace tensix {

class KernelAnalysis {
  llvm::DominatorTree dom;
  llvm::LoopInfo loops;
  llvm::TargetLibraryInfoImpl library;
  llvm::TargetLibraryInfo tli;
  llvm::AssumptionCache assumptions;
  llvm::ScalarEvolution se;
  llvm::StringMap<llvm::CallInst *> coordinates;
  const llvm::SCEV *index = nullptr;

  bool isGlobalIndex(llvm::Value *v) {
    if (coordinates.size() != 3)
      return false;
    auto *ty = v->getType();
    auto *block = se.getTruncateOrZeroExtend(
        se.getSCEV(coordinates.lookup("tt_block_idx_x")), ty);
    auto *dim = se.getTruncateOrZeroExtend(
        se.getSCEV(coordinates.lookup("tt_block_dim_x")), ty);
    auto *thread = se.getTruncateOrZeroExtend(
        se.getSCEV(coordinates.lookup("tt_thread_idx_x")), ty);
    return se.getSCEV(v) == se.getAddExpr(se.getMulExpr(block, dim), thread);
  }

  bool analyzeDomain(llvm::CondBrInst &guard, llvm::Argument *count) {
    using namespace llvm;
    auto *cmp = dyn_cast<ICmpInst>(guard.getCondition());
    if (!cmp)
      return false;
    auto pred = cmp->getPredicate();
    auto *block = store->getParent();
    if (!dom.dominates(BasicBlockEdge(guard.getParent(), guard.getSuccessor(0)),
                       block)) {
      if (!dom.dominates(
              BasicBlockEdge(guard.getParent(), guard.getSuccessor(1)), block))
        return false;
      pred = cmp->getInversePredicate();
    }
    Value *lhs = cmp->getOperand(0), *rhs = cmp->getOperand(1);
    if (auto *loop = loops.getLoopFor(block)) {
      if (rhs == count) {
        std::swap(lhs, rhs);
        pred = ICmpInst::getSwappedPredicate(pred);
      }
      auto *limit = dyn_cast<ConstantInt>(rhs);
      if (lhs != count || !limit || loop->getParentLoop() ||
          !loop->getExitingBlock() ||
          !dom.dominates(block, loop->getExitingBlock()))
        return false;
      auto domain = ConstantRange::makeExactICmpRegion(pred, limit->getValue());
      unsigned bits = count->getType()->getIntegerBitWidth();
      ConstantRange positive(APInt(bits, 1), APInt::getSignedMinValue(bits));
      if (!domain.contains(positive) || domain.contains(APInt(bits, 0)))
        return false;
      auto *backedges = se.getBackedgeTakenCount(loop);
      if (isa<SCEVCouldNotCompute>(backedges))
        return false;
      auto *ty = backedges->getType();
      if (se.getAddExpr(backedges, se.getOne(ty)) !=
          se.getTruncateOrZeroExtend(se.getSCEV(count), ty))
        return false;
      index = se.getAddRecExpr(se.getZero(ty), se.getOne(ty), loop, {});
      return true;
    }
    if (pred == ICmpInst::ICMP_SGT || pred == ICmpInst::ICMP_UGT) {
      std::swap(lhs, rhs);
      pred = ICmpInst::getSwappedPredicate(pred);
    }
    if (isa<SExtInst, ZExtInst>(rhs))
      rhs = cast<CastInst>(rhs)->getOperand(0);
    if ((pred != ICmpInst::ICMP_SLT && pred != ICmpInst::ICMP_ULT) ||
        rhs != count || !isGlobalIndex(lhs))
      return false;
    index = se.getSCEV(lhs);
    return true;
  }

  const llvm::SCEV *byteOffset(const llvm::SCEV *element) {
    return se.getMulExpr(element,
                         se.getConstant(element->getType(), sizeof(float)));
  }

public:
  llvm::StoreInst *store = nullptr;
  llvm::SmallVector<llvm::LoadInst *, 2> loads;

  explicit KernelAnalysis(llvm::Function &fn)
      : dom(fn), loops(dom), library(fn.getParent()->getTargetTriple()),
        tli(library), assumptions(fn), se(fn, tli, assumptions, dom, loops) {}

  const char *analyze(llvm::Function &fn) {
    using namespace llvm;
    CondBrInst *guard = nullptr;
    for (auto &inst : instructions(fn)) {
      if (auto *br = dyn_cast<CondBrInst>(&inst)) {
        auto *loop = loops.getLoopFor(br->getParent());
        if (loop && loop->getExitingBlock() == br->getParent())
          continue;
        if (guard || loop)
          return "unsupported control dependence";
        guard = br;
      } else if (auto *call = dyn_cast<CallInst>(&inst)) {
        auto *callee = call->getCalledFunction();
        if (!callee || !call->arg_empty() || !call->getType()->isIntegerTy(32))
          return "unsupported device call";
        auto name = callee->getName();
        if (name != "tt_thread_idx_x" && name != "tt_block_idx_x" &&
            name != "tt_block_dim_x")
          return "unsupported device intrinsic";
        coordinates[name] = call;
      } else if (auto *load = dyn_cast<LoadInst>(&inst)) {
        if (!load->isSimple() || !load->getType()->isFloatTy())
          return "expected simple Float32 loads";
        loads.push_back(load);
      } else if (auto *out = dyn_cast<StoreInst>(&inst)) {
        if (store || !out->isSimple() ||
            !out->getValueOperand()->getType()->isFloatTy())
          return "expected one simple Float32 store";
        store = out;
      } else if (inst.mayHaveSideEffects() || inst.mayReadOrWriteMemory() ||
                 isa<AllocaInst>(inst) ||
                 (inst.isTerminator() && !isa<ReturnInst, UncondBrInst>(inst)))
        return "unsupported memory or control operation";
    }
    if (!store || !guard ||
        !analyzeDomain(*guard, fn.getArg(fn.arg_size() - 1)))
      return "expected global_idx.x < n or a unit-stride loop from zero to n";
    for (auto *load : loads)
      if (!dom.dominates(load, store) || !dom.dominates(guard, load))
        return "loads must be guarded and dominate the store";
    return nullptr;
  }

  llvm::Argument *stream(llvm::Value *ptr) {
    auto *arg = llvm::dyn_cast<llvm::Argument>(llvm::getUnderlyingObject(ptr));
    if (!arg || ptr->getType()->getPointerAddressSpace() != 0)
      return nullptr;
    auto *ty = se.getEffectiveSCEVType(ptr->getType());
    auto *offset = byteOffset(se.getTruncateOrSignExtend(index, ty));
    return se.getSCEV(ptr) == se.getAddExpr(se.getSCEV(arg), offset) ? arg
                                                                     : nullptr;
  }

  llvm::Loop *loopOf(llvm::Instruction *inst) {
    return loops.getLoopFor(inst->getParent());
  }

  // Tile multiplication consumes one contiguous row and one strided column.
  bool isTileAccess(llvm::LoadInst *load, llvm::Loop *loop, unsigned width,
                    bool row) {
    using namespace llvm;
    auto *ptr = load->getPointerOperand();
    auto *base = dyn_cast<Argument>(getUnderlyingObject(ptr));
    auto *access = dyn_cast<SCEVAddRecExpr>(se.getSCEV(ptr));
    if (!base || !access || !access->isAffine() || access->getLoop() != loop)
      return false;
    auto *ty = se.getEffectiveSCEVType(ptr->getType());
    auto *size = se.getConstant(ty, width);
    auto *id = se.getTruncateOrSignExtend(index, ty);
    const SCEV *start =
        row ? se.getMulExpr(se.getUDivExpr(id, size), size).getPointer()
            : se.getURemExpr(id, size);
    auto *step = row ? se.getOne(ty) : size;
    const SCEV *expected = se.getAddExpr(se.getSCEV(base), byteOffset(start));
    return access->getStart().getPointer() == expected &&
           access->getStepRecurrence(se).getPointer() == byteOffset(step);
  }

  bool contraction(llvm::Instruction &sum, llvm::LoadInst *&row,
                   llvm::LoadInst *&col) {
    using namespace llvm;
    using namespace llvm::PatternMatch;
    auto *loop = loopOf(&sum);
    if (!loop || loop->contains(store) || loop->getParentLoop())
      return false;
    unsigned width = se.getSmallConstantTripCount(loop);
    constexpr unsigned tileWidth = 32;
    if (width != tileWidth)
      return false;
    if (sum.getOpcode() != Instruction::FAdd)
      return false;
    Value *acc = sum.getOperand(0), *term = sum.getOperand(1);
    if (!isa<PHINode>(acc))
      std::swap(acc, term);
    auto *phi = dyn_cast<PHINode>(acc);
    RecurrenceDescriptor reduction;
    if (!phi || phi->getParent() != loop->getHeader() ||
        !RecurrenceDescriptor::isReductionPHI(phi, loop, reduction) ||
        reduction.getRecurrenceKind() != RecurKind::FAdd ||
        reduction.getLoopExitInstr() != &sum)
      return false;
    Value *seed = reduction.getRecurrenceStartValue();
    Value *a, *b;
    if (!match(seed, m_Zero()) || !match(term, m_FMul(m_Value(a), m_Value(b))))
      return false;
    row = dyn_cast<LoadInst>(a);
    col = dyn_cast<LoadInst>(b);
    if (!row || !col)
      return false;
    if (isTileAccess(row, loop, width, true))
      return isTileAccess(col, loop, width, false);
    std::swap(row, col);
    return isTileAccess(row, loop, width, true) &&
           isTileAccess(col, loop, width, false);
  }
};
} // namespace tensix
