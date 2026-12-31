#include "HAL/M_driver_memory.h"
#include "Session.h"
#include <cstring>

using namespace Tensix;

M_driver_status_t M_driver_memory_alloc_pinned(M_driver_context_t context,
                                               [[maybe_unused]] uint64_t size,
                                               M_driver_memory_t *memory) {
  if (context == nullptr)
    return M_DRIVER_STATUS_BAD_CONTEXT;
  if (memory == nullptr)
    return M_DRIVER_STATUS_INVALID_ARG;
  return M_DRIVER_STATUS_UNIMPLEMENTED;
}

M_driver_status_t
M_driver_memory_free_pinned(M_driver_context_t context,
                            [[maybe_unused]] M_driver_memory_t memory) {
  if (context == nullptr)
    return M_DRIVER_STATUS_BAD_CONTEXT;
  return M_DRIVER_STATUS_UNIMPLEMENTED;
}

M_driver_status_t M_driver_memory_alloc_sync(M_driver_context_t context,
                                             uint64_t size,
                                             M_driver_memory_t *memory) {
  if (context == nullptr)
    return M_DRIVER_STATUS_BAD_CONTEXT;
  if (memory == nullptr)
    return M_DRIVER_STATUS_INVALID_ARG;
  *memory = nullptr;
  if (!size)
    return 0;
  if (size > UINT32_MAX)
    return M_DRIVER_STATUS_OUT_OF_MEMORY;
  auto &s = *context->session;
  std::lock_guard<std::mutex> guard(s.mutex);
  // Use logical addresses because DRAM offsets can repeat across banks.
  if (s.nextAddress > UINT64_MAX - size - 4095)
    return M_DRIVER_STATUS_OUT_OF_MEMORY;
  tt_buf *buffer = nullptr;
  if (s.check(s.tt_allocFn(s.dev, size, 4096, &buffer)))
    return M_DRIVER_STATUS_OUT_OF_MEMORY;
  uint64_t address = s.nextAddress;
  s.nextAddress += (size + 4095) / 4096 * 4096;
  s.buffers.emplace(address, Allocation{size, buffer});
  *memory = new M_driver_memory{context, address, size};
  return 0;
}

M_driver_status_t M_driver_memory_free_sync(M_driver_context_t context,
                                            M_driver_memory_t memory) {
  if (context == nullptr)
    return M_DRIVER_STATUS_BAD_CONTEXT;
  if (!memory)
    return 0;
  if (memory->context != context)
    return M_DRIVER_STATUS_BAD_MEMORY;
  auto &s = *context->session;
  std::lock_guard<std::mutex> guard(s.mutex);
  auto it = s.buffers.find(memory->address);
  if (it == s.buffers.end())
    return M_DRIVER_STATUS_BAD_MEMORY;
  if (auto error = s.check(s.tt_freeFn(s.dev, it->second.buffer)))
    return error;
  s.buffers.erase(it);
  delete memory;
  return 0;
}

M_driver_status_t M_driver_memory_wrap(M_driver_context_t context,
                                       uint64_t address,
                                       [[maybe_unused]] uint64_t size,
                                       [[maybe_unused]] bool owning,
                                       M_driver_memory_t *memory) {
  if (context == nullptr)
    return M_DRIVER_STATUS_BAD_CONTEXT;
  if (memory == nullptr || address == 0)
    return M_DRIVER_STATUS_INVALID_ARG;
  return M_DRIVER_STATUS_UNIMPLEMENTED;
}

M_driver_status_t M_driver_memory_unwrap(M_driver_context_t context,
                                         M_driver_memory_t memory,
                                         uint64_t *address) {
  if (context == nullptr)
    return M_DRIVER_STATUS_BAD_CONTEXT;
  if (memory == nullptr)
    return M_DRIVER_STATUS_BAD_MEMORY;
  if (address == nullptr)
    return M_DRIVER_STATUS_INVALID_ARG;
  return M_DRIVER_STATUS_UNIMPLEMENTED;
}

M_driver_status_t M_driver_memory_alloc_async(M_driver_queue_t queue,
                                              [[maybe_unused]] uint64_t size,
                                              M_driver_memory_t *memory) {
  if (queue == nullptr)
    return M_DRIVER_STATUS_BAD_QUEUE;
  if (memory == nullptr)
    return M_DRIVER_STATUS_INVALID_ARG;
  return M_DRIVER_STATUS_UNIMPLEMENTED;
}

M_driver_status_t
M_driver_memory_free_async(M_driver_queue_t queue,
                           [[maybe_unused]] M_driver_memory_t memory) {
  if (queue == nullptr)
    return M_DRIVER_STATUS_BAD_QUEUE;
  return M_DRIVER_STATUS_UNIMPLEMENTED;
}

M_driver_status_t M_driver_memory_property(M_driver_memory_t memory,
                                           const char *property_name,
                                           void *value) {
  if (memory == nullptr)
    return M_DRIVER_STATUS_BAD_MEMORY;
  if (property_name == nullptr || value == nullptr)
    return M_DRIVER_STATUS_INVALID_ARG;
  if (std::strcmp(property_name, M_DRIVER_MEMORY_PROPERTY_HOST_REACHABLE) ==
      0) {
    *static_cast<bool *>(value) = false;
    return 0;
  }
  if (std::strcmp(property_name, M_DRIVER_MEMORY_PROPERTY_ADDRESS) == 0) {
    *static_cast<uint64_t *>(value) = memory->address;
    return 0;
  }
  return M_DRIVER_STATUS_UNKNOWN_PROPERTY_NAME;
}
