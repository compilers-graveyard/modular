#include "Driver.h"

#include <new>

static constexpr int64_t kTTMojoDeviceCount = 1;

M_driver_driver::M_driver_driver() {
  devices.reserve(kTTMojoDeviceCount);
  for (int64_t i = 0; i < kTTMojoDeviceCount; i++)
    devices.emplace_back(i);
}

M_driver_status_t M_driver_driver::create(M_driver_driver_t *driver) {
  auto *created = new (std::nothrow) M_driver_driver();
  if (created == nullptr)
    return M_DRIVER_STATUS_OUT_OF_MEMORY;
  *driver = created;
  return M_DRIVER_STATUS_SUCCESS;
}

M_driver_status_t M_driver_driver::destroy(M_driver_driver_t driver) {
  delete driver;
  return M_DRIVER_STATUS_SUCCESS;
}

M_driver_status_t M_driver_driver::deviceAt(int64_t deviceId,
                                            M_driver_device_t *device) {
  if (deviceId < 0 || deviceId >= static_cast<int64_t>(devices.size()))
    return M_DRIVER_STATUS_BAD_DEVICE;
  *device = &devices[static_cast<size_t>(deviceId)];
  return M_DRIVER_STATUS_SUCCESS;
}
