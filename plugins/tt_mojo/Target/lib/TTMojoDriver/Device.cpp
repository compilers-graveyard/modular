#include "Device.h"

#include <cstdio>
#include <cstring>

M_driver_status_t M_driver_device::property(const char *propertyName,
                                            void *value) const {
  if (propertyName == nullptr || value == nullptr)
    return M_DRIVER_STATUS_INVALID_ARG;

  // Both name and arch use M_DRIVER_DEVICE_PROPERTY_MAX_LEN including the terminator.
  if (std::strcmp(propertyName, M_DRIVER_DEVICE_PROPERTY_NAME) == 0) {
    std::snprintf(static_cast<char *>(value), M_DRIVER_DEVICE_PROPERTY_MAX_LEN,
                  "tt_mojo-accel-%lld", static_cast<long long>(deviceId));
    return M_DRIVER_STATUS_SUCCESS;
  }

  if (std::strcmp(propertyName, M_DRIVER_DEVICE_PROPERTY_ARCH) == 0) {
    std::snprintf(static_cast<char *>(value), M_DRIVER_DEVICE_PROPERTY_MAX_LEN,
                  "tt_mojoisa");
    return M_DRIVER_STATUS_SUCCESS;
  }

  return M_DRIVER_STATUS_UNKNOWN_PROPERTY_NAME;
}

M_driver_status_t
M_driver_device::attribute([[maybe_unused]] int32_t attributeId,
                           int32_t *value) const {
  if (value == nullptr)
    return M_DRIVER_STATUS_INVALID_ARG;

  // An unknown attribute must return an error, since zero is a valid value.
  return M_DRIVER_STATUS_ARGUMENT_OUT_OF_RANGE;
}
