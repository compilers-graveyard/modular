#include "HAL/M_driver_driver.h"

#include "Driver.h"

#include <cstring>

M_driver_status_t M_driver_create(M_driver_version *version,
                                  M_driver_driver_t *driver) {
  if (version == nullptr || driver == nullptr)
    return M_DRIVER_STATUS_INVALID_ARG;

  // Report the actual version even if the compatibility check fails.
  const uint32_t requestedMajor = version->major;
  version->major = M_DRIVER_INTERFACE_VERSION_MAJOR;
  version->minor = M_DRIVER_INTERFACE_VERSION_MINOR;
  version->patch = M_DRIVER_INTERFACE_VERSION_PATCH;

  if (requestedMajor != M_DRIVER_INTERFACE_VERSION_MAJOR)
    return M_DRIVER_STATUS_INCOMPATIBLE_VERSION;

  return M_driver_driver::create(driver);
}

M_driver_status_t M_driver_destroy(M_driver_driver_t driver) {
  if (driver == nullptr)
    return M_DRIVER_STATUS_BAD_DRIVER;
  return M_driver_driver::destroy(driver);
}

M_driver_status_t M_driver_property([[maybe_unused]] M_driver_driver_t driver,
                                    const char *property_name, void *value) {
  if (property_name == nullptr || value == nullptr)
    return M_DRIVER_STATUS_INVALID_ARG;

  if (std::strcmp(property_name, M_DRIVER_PROPERTY_API) == 0) {
    // Keep this name in sync with GPUInfo.api and MODULAR_DRIVER_PLUGINS.
    *static_cast<const char **>(value) = "tt_mojo";
    return M_DRIVER_STATUS_SUCCESS;
  }

  if (std::strcmp(property_name, M_DRIVER_PROPERTY_VERSION) == 0) {
    auto *version = static_cast<M_driver_version *>(value);
    version->major = M_DRIVER_INTERFACE_VERSION_MAJOR;
    version->minor = M_DRIVER_INTERFACE_VERSION_MINOR;
    version->patch = M_DRIVER_INTERFACE_VERSION_PATCH;
    return M_DRIVER_STATUS_SUCCESS;
  }

  return M_DRIVER_STATUS_UNKNOWN_PROPERTY_NAME;
}
