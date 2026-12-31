#pragma once

#include "plugins/tt_mojo/common/Bundle.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Support/raw_ostream.h"

namespace Tensix {

// Arg is the original Mojo pointer position. Input circular buffers are
// allocated in argument order, but the operation uses LLVM operand order.
struct Stream {
  unsigned arg;
  unsigned cb;
};

inline void emitDataflow(llvm::raw_ostream &os, llvm::ArrayRef<Stream> streams,
                         bool write, unsigned countArg) {
  os << "#include \"api/dataflow/noc.h\"\n"
        "#include \"api/dataflow/circular_buffer.h\"\n"
        "#include \"api/tensor/noc_traits.h\"\n"
        "void kernel_main() {\n  Noc noc;\n";
  for (unsigned i = 0; i < streams.size(); ++i) {
    auto [arg, cb] = streams[i];
    os << "  constexpr auto args" << i << " = TensorAccessorArgs<";
    if (i == 0)
      os << "0";
    else
      os << "args" << i - 1 << ".next_compile_time_args_offset()";
    os << ">();\n  auto buf" << cb << " = TensorAccessor(args" << i
       << ", get_arg_val<uint32_t>(" << arg << "));\n"
       << "  CircularBuffer cb" << cb << "(" << cb << ");\n";
  }
  os << "  const uint32_t tiles = get_arg_val<uint32_t>(" << countArg
     << ");\n"
        "  for (uint32_t t = 0; t < tiles; ++t) {\n";
  for (auto stream : streams) {
    const auto cb = stream.cb;
    if (write)
      os << "    cb" << cb << ".wait_front(1);\n"
         << "    noc.async_write(cb" << cb << ", buf" << cb
         << ", get_tile_size(" << cb << "), {}, {.page_id = t});\n";
    else
      os << "    cb" << cb << ".reserve_back(1);\n"
         << "    noc.async_read(buf" << cb << ", cb" << cb << ", get_tile_size("
         << cb << "), {.page_id = t}, {});\n";
  }
  os << "    noc.async_" << (write ? "write" : "read") << "_barrier();\n";
  for (auto stream : streams)
    os << "    cb" << stream.cb << (write ? ".pop_front" : ".push_back")
       << "(1);\n";
  os << "  }\n}\n";
}

class TTKernelBuilder {
  std::string body;
  llvm::raw_string_ostream code{body};
  unsigned row = 0, col = 0;
  bool usesRelu = false, usesBinary = false;

public:
  void binary(llvm::StringRef op, unsigned lhs, unsigned rhs, unsigned dst) {
    usesBinary = true;
    code << "    " << op << "_binary_tile_init();\n"
         << "    " << op << "_binary_tile(" << lhs << ", " << rhs << ", " << dst
         << ");\n";
  }

  void relu(unsigned reg) {
    usesRelu = true;
    code << "    relu_tile_init();\n    relu_tile(" << reg << ");\n";
  }

  void matmul(unsigned lhs, unsigned rhs, unsigned dst) {
    row = lhs;
    col = rhs;
    code << "    matmul_tiles(" << lhs << ", " << rhs << ", 0, 0, " << dst
         << ");\n";
  }

  void finish(Bundle &bundle, unsigned result) {
    constexpr unsigned dst = 16;
    llvm::SmallVector<Stream, 2> inputs;
    for (unsigned arg = 0; arg <= bundle.inputs; ++arg)
      if (arg != bundle.output)
        inputs.push_back({arg, static_cast<unsigned>(inputs.size())});
    llvm::raw_string_ostream reader(bundle.reader), writer(bundle.writer);
    emitDataflow(reader, inputs, false, bundle.inputs + 1);
    emitDataflow(writer, {Stream{bundle.output, dst}}, true, bundle.inputs + 1);

    llvm::raw_string_ostream os(bundle.compute);
    os << "#include \"api/compute/compute_kernel_api.h\"\n"
          "#include \"api/compute/common.h\"\n";
    if (bundle.matmul)
      os << "#include \"api/compute/matmul.h\"\n";
    else
      os << "#include \"api/compute/tile_move_copy.h\"\n";
    if (usesRelu)
      os << "#include \"api/compute/eltwise_unary/relu.h\"\n";
    if (usesBinary)
      os << "#include \"api/compute/eltwise_binary.h\"\n"
            "#include \"api/compute/eltwise_binary_sfpu.h\"\n";
    os << "void kernel_main() {\n"
          "  const uint32_t tiles = get_arg_val<uint32_t>(0);\n";
    if (bundle.matmul)
      os << "  compute_kernel_hw_startup<SrcOrder::Reverse>(" << row << ", "
         << col << ", " << dst << ");\n"
         << "  matmul_init(" << row << ", " << col << ");\n";
    else
      os << "  compute_kernel_hw_startup(" << inputs[0].cb << ", " << dst
         << ");\n";
    os << "  for (uint32_t t = 0; t < tiles; ++t) {\n";
    for (auto input : inputs)
      os << "    cb_wait_front(" << input.cb << ", 1);\n";
    os << "    tile_regs_acquire();\n";
    if (!bundle.matmul) {
      os << "    copy_init(" << inputs[0].cb << ");\n";
      for (auto input : inputs)
        os << "    copy_tile(" << input.cb << ", 0, " << input.cb << ");\n";
    }
    os << body << "    tile_regs_commit();\n    tile_regs_wait();\n"
       << "    cb_reserve_back(" << dst << ", 1);\n"
       << "    pack_tile(" << result << ", " << dst << ");\n"
       << "    cb_push_back(" << dst
       << ", 1);\n"
          "    tile_regs_release();\n";
    for (auto input : inputs)
      os << "    cb_pop_front(" << input.cb << ", 1);\n";
    os << "  }\n}\n";
  }
};
} // namespace Tensix
