#pragma once

#include "TTKernelBuilder.h"
#include "TTLowering.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/SmallBitVector.h"
#include "llvm/IR/InstVisitor.h"

namespace Tensix {

class CodeGen : public llvm::InstVisitor<CodeGen, const char *> {
  KernelAnalysis &analysis;
  Bundle &bundle;
  TTKernelBuilder builder;
  llvm::DenseMap<llvm::Value *, unsigned> regs, remaining;
  static constexpr unsigned fp32DstTiles = 4;
  llvm::SmallBitVector live{fp32DstTiles, false};

  unsigned input(llvm::LoadInst *load) {
    auto *arg = llvm::cast<llvm::Argument>(
        llvm::getUnderlyingObject(load->getPointerOperand()));
    unsigned i = arg->getArgNo();
    return i < bundle.output ? i : i - 1;
  }

  const char *emit(llvm::Value *value) {
    if (regs.contains(value))
      return nullptr;
    auto *inst = llvm::dyn_cast<llvm::Instruction>(value);
    if (!inst || !inst->getType()->isFloatTy())
      return "expected a Float32 tile value";
    remaining[value] = value->getNumUses();
    return visit(*inst);
  }

  unsigned consume(llvm::Value *value) {
    unsigned reg = regs.lookup(value);
    if (--remaining[value] == 0)
      live.reset(reg);
    return reg;
  }

public:
  CodeGen(KernelAnalysis &analysis, Bundle &bundle)
      : analysis(analysis), bundle(bundle) {}

  const char *visitInstruction(llvm::Instruction &) {
    return "unsupported tile instruction";
  }

  const char *visitLoadInst(llvm::LoadInst &load) {
    if (!analysis.stream(load.getPointerOperand()))
      return "input and output must traverse the same elements";
    regs[&load] = input(&load);
    return nullptr;
  }

  const char *visitBinaryOperator(llvm::BinaryOperator &op) {
    using namespace llvm;
    if (analysis.loopOf(&op) != analysis.loopOf(analysis.store)) {
      LoadInst *row, *col;
      if (!analysis.contraction(op, row, col) || bundle.matmul)
        return "unsupported reduction or matrix access layout";
      bundle.matmul = true;
      --remaining[&op]; // The loop-carried use is internal to matmul_tiles.
      live.reset();
      live.set(0);
      regs[&op] = 0;
      builder.matmul(input(row), input(col), 0);
      return nullptr;
    }

    StringRef mnemonic;
    switch (op.getOpcode()) {
    case Instruction::FAdd:
      mnemonic = "add";
      break;
    case Instruction::FSub:
      mnemonic = "sub";
      break;
    case Instruction::FMul:
      mnemonic = "mul";
      break;
    default:
      return "unsupported Float32 arithmetic";
    }
    for (Value *v : op.operands())
      if (auto *why = emit(v))
        return why;
    unsigned lhs = consume(op.getOperand(0));
    unsigned rhs = consume(op.getOperand(1));
    int dst = live.find_first_unset();
    if (dst < 0)
      return "expression exceeds available Float32 tile registers";
    live.set(dst);
    regs[&op] = dst;
    builder.binary(mnemonic, lhs, rhs, dst);
    return nullptr;
  }

  const char *visitSelectInst(llvm::SelectInst &select) {
    using namespace llvm;
    auto *cmp = dyn_cast<FCmpInst>(select.getCondition());
    if (!cmp || !cmp->hasOneUse())
      return "expected a floating-point comparison";
    auto pred = cmp->getPredicate();
    Value *x = select.getTrueValue(), *bound = select.getFalseValue();
    if (isa<ConstantFP>(x)) {
      std::swap(x, bound);
      pred = FCmpInst::getInversePredicate(pred);
    }
    Value *lhs = cmp->getOperand(0), *rhs = cmp->getOperand(1);
    if (lhs == bound) {
      std::swap(lhs, rhs);
      pred = FCmpInst::getSwappedPredicate(pred);
    }
    auto *zero = dyn_cast<ConstantFP>(bound);
    if (!zero || !zero->isExactlyValue(0.0) || lhs != x || rhs != bound ||
        pred != FCmpInst::FCMP_OGT)
      return "unsupported Float32 select";
    if (auto *why = emit(x))
      return why;
    // The compare and select become one in-place SFPU operation.
    if (remaining.lookup(x) != 2)
      return "in-place ReLU would overwrite a live tile";
    unsigned reg = regs.lookup(x);
    builder.relu(reg);
    regs[&select] = reg;
    return nullptr;
  }

  const char *run() {
    using namespace llvm;
    auto *out = analysis.stream(analysis.store->getPointerOperand());
    if (!out)
      return "expected a contiguous output stream";
    bundle.output = out->getArgNo();
    for (auto *load : analysis.loads) {
      auto *arg =
          dyn_cast<Argument>(getUnderlyingObject(load->getPointerOperand()));
      if (!arg || arg == out || live.test(input(load)))
        return "expected distinct input and output streams";
      live.set(input(load));
    }
    if (live.count() != bundle.inputs)
      return "expected one stream per input";
    auto *root = analysis.store->getValueOperand();
    if (auto *why = emit(root))
      return why;
    builder.finish(bundle, regs.lookup(root));
    return nullptr;
  }
};

inline const char *lower(llvm::Function &fn, Bundle &bundle) {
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

  for (const auto &global : fn.getParent()->globals())
    if (!global.isConstant() && !global.use_empty())
      return "shared memory and mutable device globals are unsupported";

  KernelAnalysis analysis(fn);
  if (auto *why = analysis.analyze(fn))
    return why;
  bundle.name = fn.getName().str();
  bundle.boundBytes = limitType->isIntegerTy(32) ? 4 : 8;
  return CodeGen(analysis, bundle).run();
}
} // namespace Tensix
