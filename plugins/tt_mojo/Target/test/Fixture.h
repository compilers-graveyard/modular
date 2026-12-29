#ifndef PLUGINS_TTMOJO_TARGET_TEST_FIXTURE_H
#define PLUGINS_TTMOJO_TARGET_TEST_FIXTURE_H

#include "HAL/M_driver_api.h"
#include "MLRT/Driver/DeviceContext/DriverPluginSpec.h"
#include "Target/test/HALSymbolGroup.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <cstdlib>
#include <dlfcn.h>
#include <string>
#include <vector>

#define ASSERT_SUCCESS(EXPR)                                                   \
  do {                                                                         \
    M_driver_status_t status = (EXPR);                                         \
    if (status != M_DRIVER_STATUS_SUCCESS)                                     \
      ASSERT_EQ(status, M_DRIVER_STATUS_SUCCESS) << getStatusMessage(status);  \
  } while (0)

#define EXPECT_SUCCESS(EXPR)                                                   \
  do {                                                                         \
    M_driver_status_t status = (EXPR);                                         \
    if (status != M_DRIVER_STATUS_SUCCESS)                                     \
      EXPECT_EQ(status, M_DRIVER_STATUS_SUCCESS) << getStatusMessage(status);  \
  } while (0)

struct TTMojoDriverPluginTest : ::testing::Test {
  void SetUp() override {
    // An empty path indicates a broken test setup.
    const char *pluginSpec = std::getenv("MODULAR_DRIVER_PLUGINS");
    ASSERT_TRUE(pluginSpec != nullptr && pluginSpec[0] != '\0')
        << "MODULAR_DRIVER_PLUGINS is unset or empty; it must name the driver "
           "plugin shared object to load";
    auto plugins = M::Driver::parseDriverPluginSpec(pluginSpec);
    ASSERT_EQ(plugins.size(), 1u)
        << "MODULAR_DRIVER_PLUGINS must name exactly one plugin: "
        << pluginSpec;
    std::string pluginPath = plugins.front().path.str();

    soHandle = dlopen(pluginPath.c_str(), RTLD_NOW);
    ASSERT_TRUE(soHandle != nullptr)
        << "dlopen(" << pluginPath << ") failed: " << dlerror();

#define M_DRIVER_HAL_SYMBOL(group, name)                                       \
  name = reinterpret_cast<M_driver_##name##_func_ptr_t>(                       \
      dlsym(soHandle, "M_driver_" #name));                                     \
  group##_group.add(name != nullptr, "M_driver_" #name);
#include "HAL/M_driver_hal_symbols.inc"
#define M_DRIVER_HAL_GROUP(group, required)                                    \
  ASSERT_NO_FATAL_FAILURE(group##_group.check());
#include "HAL/M_driver_hal_symbols.inc"

    M_driver_version version = interfaceVersion();
    ASSERT_SUCCESS(create(&version, &driver));
    ASSERT_TRUE(driver != nullptr);
  }

  void TearDown() override {
    if (soHandle == nullptr)
      return;
    if (driver != nullptr)
      EXPECT_SUCCESS(destroy(driver));
    driver = nullptr;
    dlclose(soHandle);
    soHandle = nullptr;
  }

  static M_driver_version interfaceVersion() {
    return M_driver_version{M_DRIVER_INTERFACE_VERSION_MAJOR,
                            M_DRIVER_INTERFACE_VERSION_MINOR,
                            M_DRIVER_INTERFACE_VERSION_PATCH};
  }

  std::string getStatusMessage(M_driver_status_t status) {
    char message[1024];
    if (status_message(driver, status, message, sizeof(message)) !=
        M_DRIVER_STATUS_SUCCESS)
      return "Failed to get status message";
    return std::string(message);
  }

  void *soHandle = nullptr;
  M_driver_driver_t driver = nullptr;

#define M_DRIVER_HAL_SYMBOL(group, name)                                       \
  M_driver_##name##_func_ptr_t name = nullptr;
#define M_DRIVER_HAL_GROUP(group, required)                                    \
  HALSymbolGroup group##_group{#group, (required) != 0};
#include "HAL/M_driver_hal_symbols.inc"
};

#endif // PLUGINS_TTMOJO_TARGET_TEST_FIXTURE_H
