#include "HAL/M_driver_queue.h"
#include "Session.h"

#include "Validate.h"

#include <cstring>
#include <type_traits>

M_driver_status_t M_driver_queue_create(M_driver_context_t context,
                                        M_driver_queue_t *queue) {
  if (context == nullptr)
    return M_DRIVER_STATUS_BAD_CONTEXT;
  if (queue == nullptr)
    return M_DRIVER_STATUS_INVALID_ARG;
  *queue = new M_driver_queue{context};
  return 0;
}

M_driver_status_t M_driver_queue_destroy(M_driver_context_t context,
                                         M_driver_queue_t queue) {
  if (context == nullptr)
    return M_DRIVER_STATUS_BAD_CONTEXT;
  if (queue == nullptr)
    return M_DRIVER_STATUS_BAD_QUEUE;
  if (context != queue->context)
    return M_DRIVER_STATUS_BAD_QUEUE;
  delete queue;
  return 0;
}

M_driver_status_t M_driver_queue_copy_to_device(M_driver_queue_t queue,
                                                M_driver_memory_view_t dst,
                                                const void *src) {
  if (queue == nullptr)
    return M_DRIVER_STATUS_BAD_QUEUE;
  if (M_driver_status_t status = checkMemoryView(dst))
    return status;
  if (src == nullptr)
    return M_DRIVER_STATUS_INVALID_ARG;
  return M_driver_copy_to_device_sync(queue->context, dst, src);
}

M_driver_status_t M_driver_queue_copy_from_device(M_driver_queue_t queue,
                                                  void *dst,
                                                  M_driver_memory_view_t src) {
  if (queue == nullptr)
    return M_DRIVER_STATUS_BAD_QUEUE;
  if (dst == nullptr)
    return M_DRIVER_STATUS_INVALID_ARG;
  if (M_driver_status_t status = checkMemoryView(src))
    return status;
  return M_driver_copy_from_device_sync(queue->context, dst, src);
}

M_driver_status_t M_driver_queue_copy_intra_device(M_driver_queue_t queue,
                                                   M_driver_memory_view_t dst,
                                                   M_driver_memory_view_t src) {
  if (queue == nullptr)
    return M_DRIVER_STATUS_BAD_QUEUE;
  if (M_driver_status_t status = checkMemoryView(dst))
    return status;
  if (M_driver_status_t status = checkMemoryView(src))
    return status;
  return M_DRIVER_STATUS_UNIMPLEMENTED;
}

M_driver_status_t M_driver_queue_copy_inter_device(
    M_driver_queue_t queue, M_driver_memory_view_t dst,
    M_driver_memory_view_t src, M_driver_context_t src_context) {
  if (queue == nullptr)
    return M_DRIVER_STATUS_BAD_QUEUE;
  if (src_context == nullptr)
    return M_DRIVER_STATUS_BAD_CONTEXT;
  if (M_driver_status_t status = checkMemoryView(dst))
    return status;
  if (M_driver_status_t status = checkMemoryView(src))
    return status;
  return M_DRIVER_STATUS_UNIMPLEMENTED;
}

M_driver_status_t M_driver_queue_set_memory(M_driver_queue_t queue,
                                            M_driver_memory_view_t dst,
                                            [[maybe_unused]] uint8_t value) {
  if (queue == nullptr)
    return M_DRIVER_STATUS_BAD_QUEUE;
  if (M_driver_status_t status = checkMemoryView(dst))
    return status;
  return M_DRIVER_STATUS_UNIMPLEMENTED;
}

M_driver_status_t M_driver_queue_fill(M_driver_queue_t queue,
                                      M_driver_memory_view_t dst,
                                      [[maybe_unused]] uint64_t value,
                                      uint64_t value_size) {
  if (queue == nullptr)
    return M_DRIVER_STATUS_BAD_QUEUE;
  if (M_driver_status_t status = checkFill(dst, value_size))
    return status;
  return M_DRIVER_STATUS_UNIMPLEMENTED;
}

M_driver_status_t
M_driver_queue_execute(M_driver_queue_t queue, M_driver_function_t function,
                       M_driver_queue_execute_config_t *config, void **args,
                       uint64_t *arg_sizes, uint32_t num_args) {
  if (queue == nullptr)
    return M_DRIVER_STATUS_BAD_QUEUE;
  if (function == nullptr)
    return M_DRIVER_STATUS_BAD_FUNCTION;
  if (config == nullptr)
    return M_DRIVER_STATUS_INVALID_ARG;
  // Read raw C enum bits before rejecting an invalid mode.
  std::underlying_type_t<M_driver_queue_execute_mode_t> mode;
  std::memcpy(&mode, &config->mode, sizeof(mode));
  if (mode != M_DRIVER_QUEUE_EXECUTE_MODE_GPU &&
      mode != M_DRIVER_QUEUE_EXECUTE_MODE_NPU)
    return M_DRIVER_STATUS_INVALID_ARG;
  if (num_args > 0 && (args == nullptr || arg_sizes == nullptr))
    return M_DRIVER_STATUS_INVALID_ARG;
  if (mode != M_DRIVER_QUEUE_EXECUTE_MODE_GPU)
    return M_DRIVER_STATUS_EXECUTE_MODE_NOT_SUPPORTED;
  const auto &g = config->config.gpu;
  if (g.shared_mem_bytes || g.num_attributes || !g.block.x || !g.grid.x ||
      g.block.y != 1 || g.block.z != 1 || g.grid.y != 1 || g.grid.z != 1)
    return M_DRIVER_STATUS_UNSUPPORTED;
  auto &bundle = function->bundle;
  if (bundle.context != queue->context)
    return M_DRIVER_STATUS_BAD_FUNCTION;
  const auto &program = bundle.program;
  const unsigned count = program.inputs + 1;
  if (num_args != count + 1 || !args[count] ||
      arg_sizes[count] != program.boundBytes)
    return M_DRIVER_STATUS_INVALID_ARG;
  uint64_t n = 0;
  std::memcpy(&n, args[count], program.boundBytes);
  if (program.matmul && n != 1024)
    return M_DRIVER_STATUS_ARGUMENT_OUT_OF_RANGE;
  if (n > INT32_MAX || uint64_t(g.grid.x) * g.block.x < n)
    return M_DRIVER_STATUS_ARGUMENT_OUT_OF_RANGE;
  auto &s = *queue->context->session;
  std::lock_guard<std::mutex> guard(s.mutex);
  tt_buf *buffers[3] = {};
  for (unsigned i = 0; i < count; ++i) {
    if (!args[i] || arg_sizes[i] != sizeof(uint64_t))
      return M_DRIVER_STATUS_INVALID_ARG;
    uint64_t address;
    std::memcpy(&address, args[i], sizeof(address));
    auto it = s.buffers.find(address);
    if (it == s.buffers.end() || n * sizeof(float) > it->second.bytes)
      return M_DRIVER_STATUS_BAD_MEMORY;
    buffers[i] = it->second.buffer;
  }
  for (unsigned i = 0; i < count; ++i)
    if (i != program.output && buffers[i] == buffers[program.output])
      return M_DRIVER_STATUS_BAD_MEMORY;
  const tt_kernels kernels{program.reader.c_str(), program.compute.c_str(),
                           program.writer.c_str(), program.output,
                           program.matmul,         program.inputs};
  return s.check(
      s.tt_launchFn(s.dev, &kernels, buffers, static_cast<uint32_t>(n)));
}

M_driver_status_t M_driver_queue_record_event(M_driver_queue_t queue,
                                              M_driver_event_t event) {
  if (queue == nullptr)
    return M_DRIVER_STATUS_BAD_QUEUE;
  if (event == nullptr)
    return M_DRIVER_STATUS_BAD_EVENT;
  return M_DRIVER_STATUS_UNIMPLEMENTED;
}

M_driver_status_t M_driver_queue_wait_for_events(M_driver_queue_t queue,
                                                 M_driver_event_t *events,
                                                 uint32_t num_events) {
  if (queue == nullptr)
    return M_DRIVER_STATUS_BAD_QUEUE;
  if (num_events > 0 && events == nullptr)
    return M_DRIVER_STATUS_INVALID_ARG;
  for (uint32_t i = 0; i < num_events; i++)
    if (events[i] == nullptr)
      return M_DRIVER_STATUS_BAD_EVENT;
  return M_DRIVER_STATUS_UNIMPLEMENTED;
}

M_driver_status_t M_driver_queue_synchronize(M_driver_queue_t queue) {
  if (queue == nullptr)
    return M_DRIVER_STATUS_BAD_QUEUE;
  auto &s = *queue->context->session;
  std::lock_guard<std::mutex> guard(s.mutex);
  return s.check(s.tt_finishFn(s.dev));
}

M_driver_status_t M_driver_queue_is_stream(M_driver_queue_t queue,
                                           bool *is_stream) {
  if (queue == nullptr)
    return M_DRIVER_STATUS_BAD_QUEUE;
  if (is_stream == nullptr)
    return M_DRIVER_STATUS_INVALID_ARG;
  return M_DRIVER_STATUS_UNIMPLEMENTED;
}

M_driver_status_t M_driver_queue_property(M_driver_queue_t queue,
                                          const char *property_name,
                                          void *value) {
  if (queue == nullptr)
    return M_DRIVER_STATUS_BAD_QUEUE;
  if (property_name == nullptr || value == nullptr)
    return M_DRIVER_STATUS_INVALID_ARG;
  return M_DRIVER_STATUS_UNKNOWN_PROPERTY_NAME;
}

M_driver_status_t
M_driver_queue_launch_host_func(M_driver_queue_t queue, void (*fn)(void *),
                                [[maybe_unused]] void *user_data) {
  if (queue == nullptr)
    return M_DRIVER_STATUS_BAD_QUEUE;
  if (fn == nullptr)
    return M_DRIVER_STATUS_INVALID_ARG;
  return M_DRIVER_STATUS_UNIMPLEMENTED;
}
