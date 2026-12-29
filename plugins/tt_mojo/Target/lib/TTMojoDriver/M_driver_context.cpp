#include "Session.h"
#include <utility>

#include "HAL/M_driver_context.h"
#include "Validate.h"

namespace {
M_driver_status_t copy(M_driver_context_t context, M_driver_memory_view_t view,
                       const void *src, void *dst) {
  if (!view->size)
    return 0;
  auto *mem = view->memory;
  if (mem->context != context || view->offset > mem->bytes ||
      view->size > mem->bytes - view->offset)
    return M_DRIVER_STATUS_BAD_MEMORY;
  auto &s = *context->session;
  std::lock_guard<std::mutex> guard(s.mutex);
  auto it = s.buffers.find(mem->address);
  if (it == s.buffers.end())
    return M_DRIVER_STATUS_BAD_MEMORY;
  auto *buf = it->second.buffer;
  if (src)
    return s.check(s.tt_write_atFn(s.dev, buf, src, view->offset, view->size));
  return s.check(s.tt_read_atFn(s.dev, buf, dst, view->offset, view->size));
}
} // namespace

M_driver_status_t M_driver_context_create(M_driver_device_t device,
                                          M_driver_context_t *context) {
  if (device == nullptr)
    return M_DRIVER_STATUS_BAD_DEVICE;
  if (context == nullptr)
    return M_DRIVER_STATUS_INVALID_ARG;
  // The metadata-only device probe must work without loading Metalium.
  auto session = tensix::Session::open();
  if (!session)
    return M_DRIVER_STATUS_BAD_DEVICE;
  *context = new M_driver_context{std::move(session)};
  return M_DRIVER_STATUS_SUCCESS;
}

M_driver_status_t M_driver_context_destroy(M_driver_context_t context) {
  if (context == nullptr)
    return M_DRIVER_STATUS_BAD_CONTEXT;
  delete context;
  return 0;
}

M_driver_status_t M_driver_context_set_current(M_driver_context_t context) {
  if (context == nullptr)
    return M_DRIVER_STATUS_BAD_CONTEXT;
  return M_DRIVER_STATUS_UNIMPLEMENTED;
}

M_driver_status_t M_driver_context_get_current_driver_context(
    M_driver_context_t context, M_driver_native_handle_t *driver_context) {
  if (context == nullptr)
    return M_DRIVER_STATUS_BAD_CONTEXT;
  if (driver_context == nullptr)
    return M_DRIVER_STATUS_INVALID_ARG;
  return M_DRIVER_STATUS_UNIMPLEMENTED;
}

// A zero `driver_context` is legal: it restores "nothing was current".
M_driver_status_t M_driver_context_set_current_driver_context(
    M_driver_context_t context,
    [[maybe_unused]] M_driver_native_handle_t driver_context) {
  if (context == nullptr)
    return M_DRIVER_STATUS_BAD_CONTEXT;
  return M_DRIVER_STATUS_UNIMPLEMENTED;
}

M_driver_status_t M_driver_context_memory_info(M_driver_context_t context,
                                               uint64_t *free,
                                               uint64_t *total) {
  if (context == nullptr)
    return M_DRIVER_STATUS_BAD_CONTEXT;
  if (free == nullptr || total == nullptr)
    return M_DRIVER_STATUS_INVALID_ARG;
  return M_DRIVER_STATUS_UNIMPLEMENTED;
}

M_driver_status_t M_driver_copy_to_device_sync(M_driver_context_t context,
                                               M_driver_memory_view_t dst,
                                               const void *src) {
  if (context == nullptr)
    return M_DRIVER_STATUS_BAD_CONTEXT;
  if (M_driver_status_t status = checkMemoryView(dst))
    return status;
  if (src == nullptr)
    return M_DRIVER_STATUS_INVALID_ARG;
  return copy(context, dst, src, nullptr);
}

M_driver_status_t M_driver_copy_from_device_sync(M_driver_context_t context,
                                                 void *dst,
                                                 M_driver_memory_view_t src) {
  if (context == nullptr)
    return M_DRIVER_STATUS_BAD_CONTEXT;
  if (dst == nullptr)
    return M_DRIVER_STATUS_INVALID_ARG;
  if (M_driver_status_t status = checkMemoryView(src))
    return status;
  return copy(context, src, nullptr, dst);
}

M_driver_status_t M_driver_copy_intra_device_sync(M_driver_context_t context,
                                                  M_driver_memory_view_t dst,
                                                  M_driver_memory_view_t src) {
  if (context == nullptr)
    return M_DRIVER_STATUS_BAD_CONTEXT;
  if (M_driver_status_t status = checkMemoryView(dst))
    return status;
  if (M_driver_status_t status = checkMemoryView(src))
    return status;
  return M_DRIVER_STATUS_UNIMPLEMENTED;
}

M_driver_status_t M_driver_copy_inter_device_sync(
    M_driver_context_t context, M_driver_memory_view_t dst,
    M_driver_memory_view_t src, M_driver_context_t src_context) {
  if (context == nullptr || src_context == nullptr)
    return M_DRIVER_STATUS_BAD_CONTEXT;
  if (M_driver_status_t status = checkMemoryView(dst))
    return status;
  if (M_driver_status_t status = checkMemoryView(src))
    return status;
  return M_DRIVER_STATUS_UNIMPLEMENTED;
}

M_driver_status_t M_driver_set_memory_sync(M_driver_context_t context,
                                           M_driver_memory_view_t dst,
                                           [[maybe_unused]] uint8_t value) {
  if (context == nullptr)
    return M_DRIVER_STATUS_BAD_CONTEXT;
  if (M_driver_status_t status = checkMemoryView(dst))
    return status;
  return M_DRIVER_STATUS_UNIMPLEMENTED;
}

M_driver_status_t M_driver_fill_sync(M_driver_context_t context,
                                     M_driver_memory_view_t dst,
                                     [[maybe_unused]] uint64_t value,
                                     uint64_t value_size) {
  if (context == nullptr)
    return M_DRIVER_STATUS_BAD_CONTEXT;
  if (M_driver_status_t status = checkFill(dst, value_size))
    return status;
  return M_DRIVER_STATUS_UNIMPLEMENTED;
}
