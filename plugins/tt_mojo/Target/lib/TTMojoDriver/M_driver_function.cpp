#include "Session.h"
#include <string_view>

#include "HAL/M_driver_function.h"

M_driver_status_t M_driver_function_load(M_driver_context_t context,
                                         M_driver_runtime_bundle_t bundle,
                                         const char *function_name,
                                         uint64_t function_name_len,
                                         M_driver_function_t *function) {
  if (context == nullptr)
    return M_DRIVER_STATUS_BAD_CONTEXT;
  if (bundle == nullptr)
    return M_DRIVER_STATUS_BAD_BUNDLE;
  if (function_name == nullptr || function == nullptr)
    return M_DRIVER_STATUS_INVALID_ARG;
  if (context != bundle->context)
    return M_DRIVER_STATUS_BAD_BUNDLE;
  if (bundle->program.name != std::string_view(function_name, function_name_len))
    return M_DRIVER_STATUS_UNKNOWN_SYMBOL;
  *function = new M_driver_function{*bundle};
  return 0;
}

M_driver_status_t M_driver_function_unload(M_driver_context_t context,
                                           M_driver_function_t function) {
  if (context == nullptr)
    return M_DRIVER_STATUS_BAD_CONTEXT;
  if (function == nullptr)
    return M_DRIVER_STATUS_BAD_FUNCTION;
  if (context != function->bundle.context)
    return M_DRIVER_STATUS_BAD_FUNCTION;
  delete function;
  return 0;
}

M_driver_status_t M_driver_function_property(M_driver_context_t context,
                                             M_driver_function_t function,
                                             const char *property_name,
                                             void *value) {
  if (context == nullptr)
    return M_DRIVER_STATUS_BAD_CONTEXT;
  if (function == nullptr)
    return M_DRIVER_STATUS_BAD_FUNCTION;
  if (property_name == nullptr || value == nullptr)
    return M_DRIVER_STATUS_INVALID_ARG;
  return M_DRIVER_STATUS_UNIMPLEMENTED;
}

M_driver_status_t M_driver_function_set_attribute(
    M_driver_context_t context, M_driver_function_t function,
    [[maybe_unused]] int32_t attribute, [[maybe_unused]] int32_t value) {
  if (context == nullptr)
    return M_DRIVER_STATUS_BAD_CONTEXT;
  if (function == nullptr)
    return M_DRIVER_STATUS_BAD_FUNCTION;
  return M_DRIVER_STATUS_UNIMPLEMENTED;
}

M_driver_status_t M_driver_function_occupancy_max_active_blocks(
    M_driver_context_t context, M_driver_function_t function,
    [[maybe_unused]] int32_t block_size,
    [[maybe_unused]] uint64_t dynamic_shared_memory_bytes,
    int32_t *num_blocks) {
  if (context == nullptr)
    return M_DRIVER_STATUS_BAD_CONTEXT;
  if (function == nullptr)
    return M_DRIVER_STATUS_BAD_FUNCTION;
  if (num_blocks == nullptr)
    return M_DRIVER_STATUS_INVALID_ARG;
  return M_DRIVER_STATUS_UNIMPLEMENTED;
}
