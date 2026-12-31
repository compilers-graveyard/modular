#include <cstdio>
#include <cstdlib>
#include <string>

#include "Mojo/Compiler/Target/TargetBackend.h"
#include "Support/SymbolExport.h"
#include "Target/Host/HostBackend.h"
#include "Target/TargetLowering.h"
#include "Target/TargetTraits.h"
#include "mlir/Dialect/LLVMIR/LLVMDialect.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/IR/Module.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/raw_ostream.h"
#include "llvm/TargetParser/Triple.h"

#include "Dataflow.h"

namespace {
bool writeDump(llvm::StringRef dir, llvm::StringRef file,
               llvm::StringRef data) {
  llvm::SmallString<256> path(dir);
  llvm::sys::path::append(path, file);
  std::error_code ec;
  llvm::raw_fd_ostream os(path, ec);
  if (ec)
    return false;
  os << data;
  os.close();
  return !os.has_error();
}

struct PluginAnnouncer {
  PluginAnnouncer() { std::fputs("TT Mojo Plugin enabled\n", stderr); }
};

[[maybe_unused]] const PluginAnnouncer announcer;
} // namespace

MODULAR_EXPORT const M::KGEN::TargetTraits *M_KGEN_getTargetTraits();
MODULAR_EXPORT const M::KGEN::TargetLowering *M_KGEN_getTargetLowering();
MODULAR_EXPORT const M::KGEN::TargetBackend *M_KGEN_getTargetBackend();

namespace M::KGEN {
namespace LLVM = mlir::LLVM;

struct TTTraits final : TargetTraits {
  llvm::StringRef name() const override { return "tt"; }
  bool matches(const llvm::Triple &triple) const override {
    return triple.getArchName() == "tensix64" && triple.getVendorName() == "tt";
  }
  bool isGPU() const override { return true; }
  llvm::StringRef getAsmExtension() const override { return ".ttbin"; }
  llvm::StringRef getLLVMExtension() const override { return ".ll"; }
  llvm::StringRef getObjectExtension() const override { return ".ttbin"; }
  llvm::StringRef getBitcodeExtension() const override { return ".bc"; }
  llvm::ArrayRef<EmissionKind> supportedEmissionKinds() const override {
    return commonEmissionKinds();
  }
  bool isBaseTarget() const override { return false; }
};

class TTLowering final : public TargetLowering {
public:
  const TargetTraits *traits() const override {
    return M_KGEN_getTargetTraits();
  }

  void markExportedKernel(mlir::Operation *func) const override {
    mlir::cast<LLVM::LLVMFuncOp>(func).setCConv(
        LLVM::cconv::CConv::SPIR_KERNEL);
  }

  bool isExportedKernel(mlir::Operation *func) const override {
    return mlir::cast<LLVM::LLVMFuncOp>(func).getCConv() ==
           LLVM::cconv::CConv::SPIR_KERNEL;
  }

  llvm::StringRef getKernelByValArgAttrName() const override {
    return LLVM::LLVMDialect::getByValAttrName();
  }

  bool isBaseTarget() const override { return false; }
};

class TTBackend final : public HostBackend {
public:
  const TargetTraits *traits() const override {
    return M_KGEN_getTargetTraits();
  }

  bool isOffload() const override { return true; }

  CompilationOptions
  adjustOptionsForTargetMachine(const CompilationOptions &options,
                                llvm::StringRef) const override {
    CompilationOptions adjusted = options;
    adjusted.targetCpu = "generic-rv64";
    adjusted.targetTriple = "riscv64-tt-unknown-elf";
    return adjusted;
  }

  void finalizeModuleForTarget(llvm::Module &module, llvm::TargetMachine &,
                               llvm::StringRef) const override {
    for (llvm::Function &fn : module) {
      fn.removeFnAttr("target-cpu");
      fn.removeFnAttr("target-features");
    }
  }

  ErrorOr<BufferRef> emitAssembly(llvm::Module &module,
                                  EmitContext &ctx) const override {
    return emitObject(module, ctx);
  }

  ErrorOr<BufferRef> emitObject(llvm::Module &module,
                                EmitContext &) const override {
    llvm::Function *kernel = nullptr;
    for (auto &fn : module) {
      if (fn.isDeclaration())
        continue;
      if (kernel || fn.getCallingConv() != llvm::CallingConv::SPIR_KERNEL)
        return Error("TT: expected one independent device kernel");
      kernel = &fn;
    }
    if (!kernel)
      return Error("TT: no exported kernel");

    Tensix::Bundle bundle;
    if (const char *why = Tensix::lower(*kernel, bundle))
      return Error(llvm::Twine("Unsupported on TT: ") + why);

    if (const char *dir = std::getenv("TT_MOJO_DUMP_DIR"); dir && *dir) {
      if (auto ec = llvm::sys::fs::create_directories(dir))
        return Error("failed to create TT dump directory: " + ec.message());
      std::string ir;
      llvm::raw_string_ostream stream(ir);
      module.print(stream, nullptr);
      if (!writeDump(dir, "reader.cpp", bundle.reader) ||
          !writeDump(dir, "compute.cpp", bundle.compute) ||
          !writeDump(dir, "writer.cpp", bundle.writer) ||
          !writeDump(dir, "tt_module.ll", ir))
        return Error("failed to write TT kernel dump");
    }
    // for kernel inspecting
    const std::string dir = "/tmp/tt_mojo/build/" + bundle.name;
    if (auto ec = llvm::sys::fs::create_directories(dir))
      return Error("failed to create TT dump directory: " + ec.message());
    std::string ir;
    llvm::raw_string_ostream stream(ir);
    module.print(stream, nullptr);
    if (!writeDump(dir, "reader.cpp", bundle.reader) ||
        !writeDump(dir, "compute.cpp", bundle.compute) ||
        !writeDump(dir, "writer.cpp", bundle.writer) ||
        !writeDump(dir, "tt_module.ll", ir))
      return Error("failed to write TT kernel dump");
    WriteableBufferRef buf = WriteableBuffer::get();
    *buf << Tensix::encode(bundle);
    return buf;
  }
  bool isBaseTarget() const override { return false; }
};
} // namespace M::KGEN

const M::KGEN::TargetTraits *M_KGEN_getTargetTraits() {
  static const M::KGEN::TTTraits instance;
  return &instance;
}

const M::KGEN::TargetLowering *M_KGEN_getTargetLowering() {
  static const M::KGEN::TTLowering instance;
  return &instance;
}

const M::KGEN::TargetBackend *M_KGEN_getTargetBackend() {
  static const M::KGEN::TTBackend instance;
  return &instance;
}
