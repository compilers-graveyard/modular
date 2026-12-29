#ifndef PLUGINS_TTMOJO_TARGET_LIB_TTMOJODRIVER_DEVICE_H
#define PLUGINS_TTMOJO_TARGET_LIB_TTMOJODRIVER_DEVICE_H

#include "HAL/M_driver_device.h"

#include <cstdint>

struct M_driver_device {
  explicit M_driver_device(int64_t deviceId) : deviceId(deviceId) {}

  int64_t id() const { return deviceId; }

  M_driver_status_t property(const char *propertyName, void *value) const;
  M_driver_status_t attribute(int32_t attributeId, int32_t *value) const;

private:
  int64_t deviceId;
};

#endif // PLUGINS_TTMOJO_TARGET_LIB_TTMOJODRIVER_DEVICE_H
