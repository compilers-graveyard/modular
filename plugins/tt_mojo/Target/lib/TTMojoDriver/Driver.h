#ifndef PLUGINS_TTMOJO_TARGET_LIB_TTMOJODRIVER_DRIVER_H
#define PLUGINS_TTMOJO_TARGET_LIB_TTMOJODRIVER_DRIVER_H

#include "Device.h"
#include "HAL/M_driver_driver.h"

#include <vector>

struct M_driver_driver {
  [[nodiscard]] static M_driver_status_t create(M_driver_driver_t *driver);
  static M_driver_status_t destroy(M_driver_driver_t driver);

  int64_t deviceCount() const { return static_cast<int64_t>(devices.size()); }

  // Device handles point into this vector. Never resize it after construction.
  M_driver_status_t deviceAt(int64_t deviceId, M_driver_device_t *device);

private:
  M_driver_driver();

  std::vector<M_driver_device> devices;
};

#endif // PLUGINS_TTMOJO_TARGET_LIB_TTMOJODRIVER_DRIVER_H
