#include "tt_shim.h"
#include <tt-metalium/data_formats/tilize_utils.hpp>
#include <tt-metalium/execution/distributed.hpp>
#include <tt-metalium/mesh/allocator.hpp>
#include <tt-metalium/mesh/legacy/device.hpp>
#include <tt-metalium/workload/legacy/host_api.hpp>
#include <tt-metalium/workload/legacy/tensor_accessor_args.hpp>

#include <cstdio>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <tt-metalium/workload/legacy/circular_buffer_constants.h>
#include <vector>

using namespace tt::tt_metal;
using namespace tt::tt_metal::distributed;

struct tt_dev {
  std::shared_ptr<MeshDevice> mesh;
  MeshCommandQueue &queue() { return mesh->mesh_command_queue(); }
};

struct tt_buf {
  tt_dev *owner;
  size_t bytes;
  std::shared_ptr<MeshBuffer> mesh;
  std::vector<uint32_t> read() {
    std::vector<uint32_t> data;
    EnqueueReadMeshBuffer(owner->queue(), data, mesh, true);
    return data;
  }
  void write(const std::vector<uint32_t> &data) {
    EnqueueWriteMeshBuffer(owner->queue(), mesh, data, true);
  }
};

namespace {
constexpr uint32_t tileElements = 1024;
constexpr uint32_t tileBytes = tileElements * sizeof(float);
thread_local char lastError[1024];

void require(bool ok, const char *message) {
  if (!ok)
    throw std::invalid_argument(message);
}

// Translate the active exception before returning through the C API.
int recordException() noexcept {
  try {
    throw;
  } catch (const std::exception &e) {
    std::snprintf(lastError, sizeof(lastError), "%s", e.what());
  } catch (...) {
    std::snprintf(lastError, sizeof(lastError), "unknown Metalium error");
  }
  return -1;
}

void bounds(tt_dev *d, tt_buf *b, size_t offset, size_t count) {
  require(d && b && b->owner == d && offset <= b->bytes &&
              count <= b->bytes - offset,
          "buffer does not contain requested range");
}

std::shared_ptr<MeshBuffer> allocate(tt_dev *d, size_t bytes, size_t page) {
  require(d && bytes && bytes <= UINT32_MAX && page == tileBytes,
          "expected 1..2^32-1 bytes and an f32 tile page");
  size_t padded = ((bytes + page - 1) / page) * page;
  return MeshBuffer::create(
      ReplicatedBufferConfig{.size = padded},
      DeviceLocalBufferConfig{.page_size = page,
                              .buffer_type = BufferType::DRAM},
      d->mesh.get());
}

void launch(tt_dev &dev, const tt_kernels &kernels, tt_buf **args, uint32_t n) {
  const unsigned inputs = kernels.inputs;
  const size_t bytes = size_t(n) * sizeof(float);
  tt_buf *buffers[3]{};
  auto *out = args[kernels.output];
  for (unsigned i = 0; i < inputs + 1; ++i) {
    buffers[i] = args[i];
    bounds(&dev, buffers[i], 0, bytes);
    require(i == kernels.output || buffers[i] != out, "aliased output");
  }
  // Use temporary tiles so the caller's inputs stay in row-major order.
  tt_buf tiled[3]{};
  if (kernels.matmul) {
    require(n == tileElements, "expected one 32x32 matmul");
    for (unsigned i = 0; i < 3; ++i) {
      require(buffers[i]->bytes == tileBytes, "expected a 32x32 buffer");
      if (i == kernels.output)
        continue;
      tiled[i] = {&dev, tileBytes, allocate(&dev, tileBytes, tileBytes)};
      tiled[i].write(tilize_nfaces(buffers[i]->read(), 32, 32));
      buffers[i] = &tiled[i];
    }
  }
  if (!n)
    return;

  // Preserve elements past n when the last tile is only partially written.
  const bool preserve = n % tileElements && out->bytes > bytes;
  auto old = preserve ? out->read() : std::vector<uint32_t>{};
  const CoreCoord core{0, 0};
  const uint32_t tiles = (n + tileElements - 1) / tileElements;
  auto prog = CreateProgram(*dev.mesh);
  auto format = tt::DataFormat::Float32;
  std::vector<uint32_t> rdArgs, wrArgs;
  unsigned nextInput = 0;
  for (unsigned i = 0; i < inputs + 1; ++i) {
    const bool write = i == kernels.output;
    unsigned cb = write ? 16 : nextInput++;
    CreateCircularBuffer(prog, core,
                         CircularBufferConfig(2 * tileBytes, {{cb, format}})
                             .set_page_size(cb, tileBytes));
    TensorAccessorArgs(*buffers[i]->mesh).append_to(write ? wrArgs : rdArgs);
  }
  const auto rd = CreateKernelFromString(
      prog, kernels.reader, core,
      DataMovementConfig{.processor = DataMovementProcessor::RISCV_0,
                         .noc = NOC::RISCV_0_default,
                         .compile_args = rdArgs});
  const auto wr = CreateKernelFromString(
      prog, kernels.writer, core,
      DataMovementConfig{.processor = DataMovementProcessor::RISCV_1,
                         .noc = NOC::RISCV_1_default,
                         .compile_args = wrArgs});
  ComputeConfig config{.math_fidelity = MathFidelity::HiFi4,
                       .fp32_dest_acc_en = true};
  if (!kernels.matmul) {
    config.unpack_to_dest_mode.resize(NUM_CIRCULAR_BUFFERS,
                                      UnpackToDestMode::Default);
    for (unsigned i = 0; i < inputs; ++i)
      config.unpack_to_dest_mode[i] = UnpackToDestMode::UnpackToDestFp32;
  }
  const auto cp = CreateKernelFromString(prog, kernels.compute, core, config);
  std::vector<uint32_t> addresses;
  for (unsigned i = 0; i < inputs + 1; ++i)
    addresses.push_back(static_cast<uint32_t>(tt_buf_addr(buffers[i])));
  addresses.push_back(tiles);
  SetRuntimeArgs(prog, rd, core, addresses);
  SetRuntimeArgs(prog, wr, core, addresses);
  SetRuntimeArgs(prog, cp, core, {tiles});
  std::fprintf(stderr, "Launch on Tensix core (%zu, %zu), tiles=%u\n",
               size_t(core.x), size_t(core.y), tiles);
  MeshWorkload workload;
  workload.add_program(MeshCoordinateRange(dev.mesh->shape()), std::move(prog));
  EnqueueMeshWorkload(dev.queue(), workload, true);
  if (kernels.matmul)
    out->write(untilize_nfaces(out->read(), 32, 32));
  if (preserve) {
    auto result = out->read();
    std::memcpy(old.data(), result.data(), bytes);
    out->write(old);
  }
}
} // namespace

const char *tt_error() { return lastError; }

int tt_open(int id, tt_dev **out) try {
  require(out && id == 0, "only device 0 is available");
  auto mesh = MeshDevice::create_unit_mesh(id);
  require(mesh && mesh->arch() == tt::ARCH::BLACKHOLE,
          "expected Blackhole device");
  *out = new tt_dev{std::move(mesh)};
  return 0;
} catch (...) {
  return recordException();
}

int tt_close(tt_dev *d) try {
  require(d, "no device");
  std::unique_ptr<tt_dev> owner(d);
  require(d->mesh->close(), "failed to close mesh");
  return 0;
} catch (...) {
  return recordException();
}

int tt_memory_info(tt_dev *d, uint64_t *available, uint64_t *total) try {
  require(d && available && total, "bad memory info request");
  auto stats = d->mesh->allocator()->get_statistics(BufferType::DRAM);
  *available = stats.total_free_bytes;
  *total = stats.total_allocatable_size_bytes;
  return 0;
} catch (...) {
  return recordException();
}

int tt_alloc(tt_dev *d, size_t bytes, size_t page, tt_buf **out) try {
  require(out, "missing buffer destination");
  *out = new tt_buf{d, bytes, allocate(d, bytes, page)};
  return 0;
} catch (...) {
  return recordException();
}

int tt_free(tt_dev *d, tt_buf *b) try {
  bounds(d, b, 0, 0);
  delete b;
  return 0;
} catch (...) {
  return recordException();
}

uint64_t tt_buf_addr(tt_buf *b) { return b ? b->mesh->address() : 0; }

int tt_finish(tt_dev *d) try {
  require(d, "no device");
  Finish(d->queue());
  return 0;
} catch (...) {
  return recordException();
}

int tt_write_at(tt_dev *d, tt_buf *b, const void *src, size_t offset,
                size_t bytes) try {
  bounds(d, b, offset, bytes);
  require(src, "missing source");
  auto data = bytes == b->bytes ? std::vector<uint32_t>(b->mesh->size() / 4)
                                : b->read();
  std::memcpy(reinterpret_cast<char *>(data.data()) + offset, src, bytes);
  b->write(data);
  return 0;
} catch (...) {
  return recordException();
}

int tt_read_at(tt_dev *d, tt_buf *b, void *dst, size_t offset,
               size_t bytes) try {
  bounds(d, b, offset, bytes);
  require(dst, "missing destination");
  auto data = b->read();
  std::memcpy(dst, reinterpret_cast<const char *>(data.data()) + offset, bytes);
  return 0;
} catch (...) {
  return recordException();
}

int tt_write(tt_dev *d, tt_buf *b, const void *src, size_t bytes) {
  return tt_write_at(d, b, src, 0, bytes);
}

int tt_read(tt_dev *d, tt_buf *b, void *dst, size_t bytes) {
  return tt_read_at(d, b, dst, 0, bytes);
}

int tt_launch(tt_dev *d, const tt_kernels *kernels, tt_buf **buffers,
              uint32_t n) try {
  require(d && kernels && kernels->reader && kernels->compute &&
              kernels->writer &&
              (kernels->inputs == 2 ||
               (kernels->inputs == 1 && !kernels->matmul)) &&
              kernels->output <= kernels->inputs && buffers && n <= INT32_MAX,
          "invalid kernel arguments");
  launch(*d, *kernels, buffers, n);
  return 0;
} catch (...) {
  return recordException();
}
