#ifndef PLUGINS_TTMOJO_TARGET_LIB_TTMOJODRIVER_VALIDATE_H
#define PLUGINS_TTMOJO_TARGET_LIB_TTMOJODRIVER_VALIDATE_H

#include "HAL/M_driver_common.h"

static inline M_driver_status_t checkMemoryView(M_driver_memory_view_t view) {
  if (view == nullptr)
    return M_DRIVER_STATUS_BAD_MEMORY;
  // An empty view may have the null handle of a zero-byte allocation.
  if (view->size == 0)
    return M_DRIVER_STATUS_SUCCESS;
  if (view->memory == nullptr)
    return M_DRIVER_STATUS_BAD_MEMORY;
  return M_DRIVER_STATUS_SUCCESS;
}

static inline M_driver_status_t checkFill(M_driver_memory_view_t dst,
                                          uint64_t valueSize) {
  if (valueSize != 1 && valueSize != 2 && valueSize != 4 && valueSize != 8)
    return M_DRIVER_STATUS_INVALID_ARG;
  if (M_driver_status_t status = checkMemoryView(dst))
    return status;
  if (dst->size % valueSize != 0)
    return M_DRIVER_STATUS_INVALID_ARG;
  return M_DRIVER_STATUS_SUCCESS;
}

#endif // PLUGINS_TTMOJO_TARGET_LIB_TTMOJODRIVER_VALIDATE_H
