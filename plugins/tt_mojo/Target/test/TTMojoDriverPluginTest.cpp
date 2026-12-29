#include "Fixture.h"

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace {
constexpr int64_t kExpectedDeviceCount = 1;

size_t terminatorOffset(const char *buffer, size_t limit) {
  for (size_t i = 0; i < limit; i++)
    if (buffer[i] == '\0')
      return i;
  return limit;
}

// Exporting legacy symbols lets an incompatible loader accept the plugin.
TEST_F(TTMojoDriverPluginTest, SharedObjectExportsNoLegacyLoaderSymbols) {
  for (const char *name :
       {"M_driver_device_get_native", "M_driver_device_arch_name_primary",
        "M_driver_create_compilation_device",
        "M_driver_destroy_compilation_device"})
    EXPECT_EQ(dlsym(soHandle, name), nullptr) << name;
}

TEST_F(TTMojoDriverPluginTest, OptionalGroups) {
  EXPECT_TRUE(memory_async_group.present());
  EXPECT_TRUE(occupancy_group.present());
  EXPECT_FALSE(tensor_map_group.present());
  EXPECT_FALSE(peer_access_group.present());
  EXPECT_FALSE(completion_flag_group.present());
  EXPECT_FALSE(completion_flag_reset_group.present());
  EXPECT_FALSE(completion_flag_address_group.present());
  EXPECT_FALSE(trace_capture_group.present());
  EXPECT_TRUE(current_context_group.present());
  EXPECT_TRUE(host_func_group.present());
  EXPECT_FALSE(queue_priority_group.present());
}

TEST_F(TTMojoDriverPluginTest, CreateOverwritesVersionWithItsOwn) {
  M_driver_version version = {M_DRIVER_INTERFACE_VERSION_MAJOR, 0xBADu, 0xBADu};

  M_driver_driver_t other = nullptr;
  ASSERT_SUCCESS(create(&version, &other));
  EXPECT_NE(other, nullptr);
  EXPECT_EQ(version.major, M_DRIVER_INTERFACE_VERSION_MAJOR);
  EXPECT_EQ(version.minor, M_DRIVER_INTERFACE_VERSION_MINOR);
  EXPECT_EQ(version.patch, M_DRIVER_INTERFACE_VERSION_PATCH);
  EXPECT_SUCCESS(destroy(other));
}

TEST_F(TTMojoDriverPluginTest, CreateRejectsNullVersion) {
  M_driver_driver_t other = nullptr;
  EXPECT_EQ(create(nullptr, &other), M_DRIVER_STATUS_INVALID_ARG);
  EXPECT_EQ(other, nullptr);
}

TEST_F(TTMojoDriverPluginTest, CreateRejectsNullDriverOut) {
  M_driver_version version = interfaceVersion();
  EXPECT_EQ(create(&version, nullptr), M_DRIVER_STATUS_INVALID_ARG);
}

TEST_F(TTMojoDriverPluginTest, CreateRejectsMismatchedMajorVersion) {
  M_driver_version version = interfaceVersion();
  version.major = M_DRIVER_INTERFACE_VERSION_MAJOR + 1;

  M_driver_driver_t other = nullptr;
  EXPECT_EQ(create(&version, &other), M_DRIVER_STATUS_INCOMPATIBLE_VERSION);
  EXPECT_EQ(other, nullptr);

  EXPECT_EQ(version.major, M_DRIVER_INTERFACE_VERSION_MAJOR);
  EXPECT_EQ(version.minor, M_DRIVER_INTERFACE_VERSION_MINOR);
  EXPECT_EQ(version.patch, M_DRIVER_INTERFACE_VERSION_PATCH);
}

TEST_F(TTMojoDriverPluginTest,
       CreateSucceedsWhenCallerMinorVersionIsGreater) {
  M_driver_version version = interfaceVersion();
  version.minor = M_DRIVER_INTERFACE_VERSION_MINOR + 1;

  M_driver_driver_t other = nullptr;
  ASSERT_SUCCESS(create(&version, &other));
  EXPECT_EQ(version.minor, M_DRIVER_INTERFACE_VERSION_MINOR);
  EXPECT_SUCCESS(destroy(other));
}

TEST_F(TTMojoDriverPluginTest, CreateSucceedsWhenCallerMinorVersionIsLesser) {
  if (M_DRIVER_INTERFACE_VERSION_MINOR == 0u)
    GTEST_SKIP() << "no lesser minor version exists to test with";

  M_driver_version version = interfaceVersion();
  version.minor = M_DRIVER_INTERFACE_VERSION_MINOR - 1;

  M_driver_driver_t other = nullptr;
  ASSERT_SUCCESS(create(&version, &other));
  EXPECT_EQ(version.minor, M_DRIVER_INTERFACE_VERSION_MINOR);
  EXPECT_SUCCESS(destroy(other));
}

TEST_F(TTMojoDriverPluginTest, DestroyRejectsNullDriver) {
  EXPECT_EQ(destroy(nullptr), M_DRIVER_STATUS_BAD_DRIVER);
}

TEST_F(TTMojoDriverPluginTest, DestroySucceedsForACreatedDriver) {
  M_driver_version version = interfaceVersion();
  M_driver_driver_t other = nullptr;
  ASSERT_SUCCESS(create(&version, &other));
  EXPECT_SUCCESS(destroy(other));
}

TEST_F(TTMojoDriverPluginTest, ApiPropertyReportsTheDriverApiName) {
  const char *api = nullptr;
  ASSERT_SUCCESS(property(driver, M_DRIVER_PROPERTY_API, &api));
  ASSERT_NE(api, nullptr);
  EXPECT_STREQ(api, "tt_mojo");
}

TEST_F(TTMojoDriverPluginTest, VersionPropertyReportsTheImplementedVersion) {
  M_driver_version version = {0xBADu, 0xBADu, 0xBADu};
  ASSERT_SUCCESS(property(driver, M_DRIVER_PROPERTY_VERSION, &version));
  EXPECT_EQ(version.major, M_DRIVER_INTERFACE_VERSION_MAJOR);
  EXPECT_EQ(version.minor, M_DRIVER_INTERFACE_VERSION_MINOR);
  EXPECT_EQ(version.patch, M_DRIVER_INTERFACE_VERSION_PATCH);
}

TEST_F(TTMojoDriverPluginTest, PropertyRejectsAnUnknownName) {
  int64_t value = 0;
  EXPECT_EQ(property(driver, "no_such_driver_property", &value),
            M_DRIVER_STATUS_UNKNOWN_PROPERTY_NAME);
}

TEST_F(TTMojoDriverPluginTest, PropertyRejectsNullArguments) {
  const char *api = nullptr;
  EXPECT_EQ(property(driver, nullptr, &api), M_DRIVER_STATUS_INVALID_ARG);
  EXPECT_EQ(property(driver, M_DRIVER_PROPERTY_API, nullptr),
            M_DRIVER_STATUS_INVALID_ARG);
}

TEST_F(TTMojoDriverPluginTest, StatusMessageDescribesAStandardStatusCode) {
  char message[64] = {};
  ASSERT_SUCCESS(status_message(driver, M_DRIVER_STATUS_BAD_DEVICE, message,
                                sizeof(message)));
  EXPECT_STREQ(message, "Bad device");
}

TEST_F(TTMojoDriverPluginTest, StatusMessageDescribesUnimplemented) {
  char message[64] = {};
  ASSERT_SUCCESS(status_message(driver, M_DRIVER_STATUS_UNIMPLEMENTED, message,
                                sizeof(message)));
  EXPECT_STREQ(message, "Unimplemented");
}

TEST_F(TTMojoDriverPluginTest, StatusMessageDescribesEveryStandardCode) {
  for (M_driver_status_t code = 0; code > -M_DRIVER_NUM_STANDARD_STATUS_CODES;
       code--) {
    char message[64] = {};
    EXPECT_SUCCESS(status_message(driver, code, message, sizeof(message)));
    EXPECT_NE(message[0], '\0') << "status " << code;
  }
}

// Standard status strings must survive subsequent lookups.
TEST_F(TTMojoDriverPluginTest, UnimplementedMessageSurvivesRepeatedLookups) {
  char first[64] = {};
  char second[64] = {};
  ASSERT_SUCCESS(status_message(driver, M_DRIVER_STATUS_UNIMPLEMENTED, first,
                                sizeof(first)));
  ASSERT_SUCCESS(status_message(driver, M_DRIVER_STATUS_UNIMPLEMENTED, second,
                                sizeof(second)));
  EXPECT_STREQ(first, second);
}

TEST_F(TTMojoDriverPluginTest, StatusMessageRejectsAPositiveStatus) {
  char message[64] = {};
  EXPECT_EQ(status_message(driver, 1, message, sizeof(message)),
            M_DRIVER_STATUS_ARGUMENT_OUT_OF_RANGE);
}

TEST_F(TTMojoDriverPluginTest, StatusMessageRejectsAStatusInNoKnownRange) {
  char message[64] = {};
  // One past the last standard code.
  EXPECT_EQ(status_message(driver, -M_DRIVER_NUM_STANDARD_STATUS_CODES, message,
                           sizeof(message)),
            M_DRIVER_STATUS_ARGUMENT_OUT_OF_RANGE);
  // The custom range, where this plugin defines nothing.
  EXPECT_EQ(status_message(driver, M_DRIVER_STATUS_CUSTOM_CODES_BASE, message,
                           sizeof(message)),
            M_DRIVER_STATUS_ARGUMENT_OUT_OF_RANGE);
}

TEST_F(TTMojoDriverPluginTest, StatusMessageRejectsANonPositiveBufferSize) {
  char message[64] = {};
  EXPECT_EQ(status_message(driver, M_DRIVER_STATUS_BAD_DEVICE, message, 0),
            M_DRIVER_STATUS_ARGUMENT_OUT_OF_RANGE);
  EXPECT_EQ(status_message(driver, M_DRIVER_STATUS_BAD_DEVICE, message, -1),
            M_DRIVER_STATUS_ARGUMENT_OUT_OF_RANGE);
}

TEST_F(TTMojoDriverPluginTest, StatusMessageRejectsANullBuffer) {
  EXPECT_NE(status_message(driver, M_DRIVER_STATUS_BAD_DEVICE, nullptr, 64),
            M_DRIVER_STATUS_SUCCESS);
}

TEST_F(TTMojoDriverPluginTest, StatusMessageTruncatesToFitTheBuffer) {
  // "Bad device" needs 11 bytes; give it 4 and guard the bytes beyond.
  char message[16];
  std::memset(message, 'x', sizeof(message));
  ASSERT_SUCCESS(
      status_message(driver, M_DRIVER_STATUS_BAD_DEVICE, message, 4));
  EXPECT_STREQ(message, "Bad");
  EXPECT_EQ(message[3], '\0');
  EXPECT_EQ(message[4], 'x') << "wrote past the end of the buffer";
}

TEST_F(TTMojoDriverPluginTest, StatusMessageTerminatesASingleByteBuffer) {
  char message[16];
  std::memset(message, 'x', sizeof(message));
  ASSERT_SUCCESS(
      status_message(driver, M_DRIVER_STATUS_BAD_DEVICE, message, 1));
  EXPECT_EQ(message[0], '\0');
  EXPECT_EQ(message[1], 'x') << "wrote past the end of the buffer";
}

TEST_F(TTMojoDriverPluginTest, DeviceCountReportsTheEnumeratedDevices) {
  int64_t count = -1;
  ASSERT_SUCCESS(device_count(driver, &count));
  EXPECT_GE(count, 0);
  EXPECT_EQ(count, kExpectedDeviceCount);
}

TEST_F(TTMojoDriverPluginTest, DeviceCountIsConsistentWithEveryOtherAnswer) {
  int64_t count = -1;
  ASSERT_SUCCESS(device_count(driver, &count));
  ASSERT_GE(count, 0);

  M_driver_device_t device = nullptr;

  if (count == 0) {
    EXPECT_EQ(device_get(driver, 0, &device), M_DRIVER_STATUS_BAD_DEVICE);
  } else {
    for (int64_t id = 0; id < count; id++) {
      device = nullptr;
      SCOPED_TRACE(testing::Message() << "device id " << id);
      EXPECT_SUCCESS(device_get(driver, id, &device));
      EXPECT_NE(device, nullptr);
    }
  }

  device = nullptr;
  EXPECT_EQ(device_get(driver, count, &device), M_DRIVER_STATUS_BAD_DEVICE);
}

TEST_F(TTMojoDriverPluginTest, DeviceCountRejectsNullDriverAndLeavesCount) {
  int64_t count = 1234;
  EXPECT_EQ(device_count(nullptr, &count), M_DRIVER_STATUS_BAD_DRIVER);
  EXPECT_EQ(count, 1234);
}

TEST_F(TTMojoDriverPluginTest, DeviceCountRejectsNullCount) {
  EXPECT_EQ(device_count(driver, nullptr), M_DRIVER_STATUS_INVALID_ARG);
}

TEST_F(TTMojoDriverPluginTest, DeviceGetReturnsEveryDeviceInRange) {
  int64_t count = 0;
  ASSERT_SUCCESS(device_count(driver, &count));
  for (int64_t id = 0; id < count; id++) {
    M_driver_device_t device = nullptr;
    ASSERT_SUCCESS(device_get(driver, id, &device));
    EXPECT_NE(device, nullptr) << "device id " << id;
  }
}

TEST_F(TTMojoDriverPluginTest, DeviceGetRejectsAnOutOfRangeDeviceId) {
  int64_t count = 0;
  ASSERT_SUCCESS(device_count(driver, &count));

  M_driver_device_t device = nullptr;
  EXPECT_EQ(device_get(driver, count, &device), M_DRIVER_STATUS_BAD_DEVICE);
  EXPECT_EQ(device_get(driver, -1, &device), M_DRIVER_STATUS_BAD_DEVICE);
}

TEST_F(TTMojoDriverPluginTest, DeviceGetRejectsNullDriver) {
  M_driver_device_t device = nullptr;
  EXPECT_EQ(device_get(nullptr, 0, &device), M_DRIVER_STATUS_BAD_DRIVER);
}

TEST_F(TTMojoDriverPluginTest, DeviceGetRejectsNullDeviceOut) {
  EXPECT_EQ(device_get(driver, 0, nullptr), M_DRIVER_STATUS_INVALID_ARG);
}

struct TTMojoDriverDeviceTest : TTMojoDriverPluginTest {
  void SetUp() override {
    TTMojoDriverPluginTest::SetUp();
    if (HasFatalFailure())
      return;

    int64_t count = 0;
    ASSERT_SUCCESS(device_count(driver, &count));
    if (count == 0)
      GTEST_SKIP() << "this plugin enumerated no devices";

    ASSERT_SUCCESS(device_get(driver, 0, &device));
    ASSERT_NE(device, nullptr);
  }

  M_driver_device_t device = nullptr;
};

TEST_F(TTMojoDriverDeviceTest, NamePropertyWritesATerminatedNameInBounds) {
  char name[M_DRIVER_DEVICE_PROPERTY_MAX_LEN + 1];
  std::memset(name, 'x', sizeof(name));
  ASSERT_SUCCESS(device_property(device, M_DRIVER_DEVICE_PROPERTY_NAME, name));
  EXPECT_EQ(name[M_DRIVER_DEVICE_PROPERTY_MAX_LEN], 'x')
      << "wrote past the documented 256-byte bound";
  EXPECT_LT(terminatorOffset(name, M_DRIVER_DEVICE_PROPERTY_MAX_LEN),
            static_cast<size_t>(M_DRIVER_DEVICE_PROPERTY_MAX_LEN))
      << "no terminator inside the documented bound";
  EXPECT_STREQ(name, "tt_mojo-accel-0");
}

TEST_F(TTMojoDriverDeviceTest, ArchPropertyWritesATerminatedArchInBounds) {
  char arch[M_DRIVER_DEVICE_PROPERTY_MAX_LEN + 1];
  std::memset(arch, 'x', sizeof(arch));
  ASSERT_SUCCESS(device_property(device, M_DRIVER_DEVICE_PROPERTY_ARCH, arch));
  EXPECT_EQ(arch[M_DRIVER_DEVICE_PROPERTY_MAX_LEN], 'x')
      << "wrote past the documented 256-byte bound";
  EXPECT_LT(terminatorOffset(arch, M_DRIVER_DEVICE_PROPERTY_MAX_LEN),
            static_cast<size_t>(M_DRIVER_DEVICE_PROPERTY_MAX_LEN))
      << "no terminator inside the documented bound";
  EXPECT_STREQ(arch, "tt_mojoisa");
}

TEST_F(TTMojoDriverDeviceTest, DevicePropertyRejectsAnUnknownName) {
  char value[M_DRIVER_DEVICE_PROPERTY_MAX_LEN] = {};
  EXPECT_EQ(device_property(device, "no_such_device_property", value),
            M_DRIVER_STATUS_UNKNOWN_PROPERTY_NAME);
}

TEST_F(TTMojoDriverDeviceTest, DevicePropertyRejectsNullDevice) {
  char value[M_DRIVER_DEVICE_PROPERTY_MAX_LEN] = {};
  EXPECT_EQ(device_property(nullptr, M_DRIVER_DEVICE_PROPERTY_NAME, value),
            M_DRIVER_STATUS_BAD_DEVICE);
}

TEST_F(TTMojoDriverDeviceTest, DevicePropertyRejectsNullArguments) {
  char value[M_DRIVER_DEVICE_PROPERTY_MAX_LEN] = {};
  EXPECT_EQ(device_property(device, nullptr, value),
            M_DRIVER_STATUS_INVALID_ARG);
  EXPECT_EQ(device_property(device, M_DRIVER_DEVICE_PROPERTY_NAME, nullptr),
            M_DRIVER_STATUS_INVALID_ARG);
}

// An unknown attribute must return an error, since zero is a valid value.
TEST_F(TTMojoDriverDeviceTest, DeviceAttributeReportsUnmappedIdsOutOfRange) {
  for (int32_t attribute : {0, 1, 16, 42, 95}) {
    int32_t value = 0;
    EXPECT_EQ(device_attribute(device, attribute, &value),
              M_DRIVER_STATUS_ARGUMENT_OUT_OF_RANGE)
        << "attribute " << attribute;
  }
}

TEST_F(TTMojoDriverDeviceTest, DeviceAttributeUnknownIdIsOutOfRange) {
  for (int32_t attribute : {-1, 100000, INT32_MAX}) {
    int32_t value = -1;
    EXPECT_EQ(device_attribute(device, attribute, &value),
              M_DRIVER_STATUS_ARGUMENT_OUT_OF_RANGE)
        << "attribute " << attribute;
  }
}

TEST_F(TTMojoDriverDeviceTest, DeviceAttributeRejectsNullDevice) {
  int32_t value = 0;
  EXPECT_EQ(device_attribute(nullptr, 0, &value), M_DRIVER_STATUS_BAD_DEVICE);
}

TEST_F(TTMojoDriverDeviceTest, DeviceAttributeRejectsNullValue) {
  EXPECT_EQ(device_attribute(device, 0, nullptr), M_DRIVER_STATUS_INVALID_ARG);
}

// These fake handles may only be checked for null, never dereferenced.
template <typename Handle>
Handle fakeHandle() {
  static char storage;
  return reinterpret_cast<Handle>(&storage);
}

constexpr M_driver_event_flags_t kUnknownEventFlag = 1u << 31;

#define EXPECT_STATUS(EXPECTED, CALL) EXPECT_EQ((CALL), (EXPECTED)) << #CALL

struct TTMojoDriverStubTest : TTMojoDriverPluginTest {
  M_driver_device_t dev = fakeHandle<M_driver_device_t>();
  M_driver_context_t ctx = fakeHandle<M_driver_context_t>();
  M_driver_memory_t mem = fakeHandle<M_driver_memory_t>();
  M_driver_queue_t queue = fakeHandle<M_driver_queue_t>();
  M_driver_event_t event = fakeHandle<M_driver_event_t>();
  M_driver_function_t func = fakeHandle<M_driver_function_t>();
  M_driver_runtime_bundle_t bundle = fakeHandle<M_driver_runtime_bundle_t>();

  M_driver_memory_view view{mem, 0, 64};
  M_driver_memory_view nullMemoryView{nullptr, 0, 64};
  char host[64] = {};

  M_driver_context_t ctxOut = nullptr;
  M_driver_memory_t memOut = nullptr;
  M_driver_queue_t queueOut = nullptr;
  M_driver_event_t eventOut = nullptr;
  M_driver_function_t funcOut = nullptr;
  M_driver_runtime_bundle_t bundleOut = nullptr;
  M_driver_native_handle_t nativeOut = 0;
  uint64_t u64Out = 0;
  uint64_t u64Out2 = 0;
  int32_t i32Out = 0;
  bool boolOut = false;

  M_driver_static_bundle staticBundle{};
  M_driver_queue_execute_config_t config{};
  M_driver_event_t events[1] = {event};
};

void noopHostFunc(void *) {}

TEST_F(TTMojoDriverStubTest, RemainingStubsReportUnimplemented) {
  constexpr M_driver_status_t U = M_DRIVER_STATUS_UNIMPLEMENTED;

  EXPECT_STATUS(U, context_set_current(ctx));
  EXPECT_STATUS(U, context_get_current_driver_context(ctx, &nativeOut));
  EXPECT_STATUS(U, context_set_current_driver_context(ctx, 0));
  EXPECT_STATUS(U, context_memory_info(ctx, &u64Out, &u64Out2));
  EXPECT_STATUS(U, copy_intra_device_sync(ctx, &view, &view));
  EXPECT_STATUS(U, copy_inter_device_sync(ctx, &view, &view, ctx));
  EXPECT_STATUS(U, set_memory_sync(ctx, &view, 0));
  EXPECT_STATUS(U, fill_sync(ctx, &view, 0, 4));

  EXPECT_STATUS(U, memory_alloc_pinned(ctx, 64, &memOut));
  EXPECT_STATUS(U, memory_free_pinned(ctx, mem));
  EXPECT_STATUS(U, memory_wrap(ctx, 0x1000, 64, false, &memOut));
  EXPECT_STATUS(U, memory_unwrap(ctx, mem, &u64Out));

  EXPECT_STATUS(U, queue_copy_intra_device(queue, &view, &view));
  EXPECT_STATUS(U, queue_copy_inter_device(queue, &view, &view, ctx));
  EXPECT_STATUS(U, queue_set_memory(queue, &view, 0));
  EXPECT_STATUS(U, queue_fill(queue, &view, 0, 8));
  EXPECT_STATUS(U, queue_record_event(queue, event));
  EXPECT_STATUS(U, queue_wait_for_events(queue, events, 1));
  EXPECT_STATUS(U, queue_is_stream(queue, &boolOut));
  EXPECT_STATUS(U, queue_launch_host_func(queue, noopHostFunc, nullptr));

  EXPECT_STATUS(U, event_create(ctx, M_DRIVER_EVENT_FLAG_NONE, &eventOut));
  EXPECT_STATUS(U,
                event_create(ctx, M_DRIVER_EVENT_FLAG_CPU_VISIBLE, &eventOut));
  EXPECT_STATUS(U, event_destroy(ctx, event));
  EXPECT_STATUS(U, event_synchronize(ctx, event));
  EXPECT_STATUS(U, is_event_ready(ctx, event, &boolOut));

  EXPECT_STATUS(U, function_property(ctx, func,
                                     M_DRIVER_FUNCTION_PROPERTY_NATIVE_HANDLE,
                                     &u64Out));
  EXPECT_STATUS(U, function_set_attribute(ctx, func, 0, 0));
}

TEST_F(TTMojoDriverStubTest, LoadCompiledKernelsByName) {
  constexpr char invalid[] = "TT283vec_add\0reader\0compute\0writer";
  staticBundle.mapped_data = {invalid, sizeof(invalid)};
  EXPECT_STATUS(M_DRIVER_STATUS_BAD_BUNDLE,
                bundle_load(ctx, &staticBundle, nullptr, &bundleOut));

  constexpr char data[] = "TT282vec_add\0reader\0compute\0writer";
  staticBundle.mapped_data = {data, sizeof(data) - 1};
  EXPECT_STATUS(M_DRIVER_STATUS_BAD_BUNDLE,
                bundle_load(ctx, &staticBundle, nullptr, &bundleOut));
  staticBundle.mapped_data = {data, sizeof(data)};
  ASSERT_EQ(bundle_load(ctx, &staticBundle, nullptr, &bundleOut),
            M_DRIVER_STATUS_SUCCESS);
  EXPECT_STATUS(M_DRIVER_STATUS_UNKNOWN_SYMBOL,
                function_load(ctx, bundleOut, "other", 5, &funcOut));
  ASSERT_EQ(function_load(ctx, bundleOut, "vec_add", 7, &funcOut),
            M_DRIVER_STATUS_SUCCESS);
  EXPECT_STATUS(M_DRIVER_STATUS_SUCCESS, function_unload(ctx, funcOut));
  EXPECT_STATUS(M_DRIVER_STATUS_SUCCESS, bundle_unload(ctx, bundleOut));
}

TEST_F(TTMojoDriverStubTest, RejectEmptyBundleAndNonGpuLaunch) {
  EXPECT_STATUS(M_DRIVER_STATUS_BAD_BUNDLE,
                bundle_load(ctx, &staticBundle, nullptr, &bundleOut));
  M_driver_queue_execute_config_t npuConfig{};
  npuConfig.mode = M_DRIVER_QUEUE_EXECUTE_MODE_NPU;
  EXPECT_STATUS(M_DRIVER_STATUS_EXECUTE_MODE_NOT_SUPPORTED,
                queue_execute(queue, func, &npuConfig, nullptr, nullptr, 0));
}

TEST_F(TTMojoDriverStubTest, QueuePropertyReportsNoNativeHandle) {
  EXPECT_STATUS(
      M_DRIVER_STATUS_UNKNOWN_PROPERTY_NAME,
      queue_property(queue, M_DRIVER_QUEUE_PROPERTY_NATIVE_HANDLE, &u64Out));
}

// Handle errors take precedence over invalid output pointers.
TEST_F(TTMojoDriverStubTest, StubsRejectNullHandles) {
  EXPECT_STATUS(M_DRIVER_STATUS_BAD_DEVICE, context_create(nullptr, nullptr));
  EXPECT_STATUS(M_DRIVER_STATUS_BAD_CONTEXT, context_destroy(nullptr));
  EXPECT_STATUS(M_DRIVER_STATUS_BAD_CONTEXT,
                context_memory_info(nullptr, nullptr, nullptr));
  EXPECT_STATUS(M_DRIVER_STATUS_BAD_CONTEXT,
                copy_inter_device_sync(ctx, &view, &view, nullptr));

  EXPECT_STATUS(M_DRIVER_STATUS_BAD_CONTEXT,
                memory_alloc_sync(nullptr, 64, nullptr));
  EXPECT_STATUS(M_DRIVER_STATUS_BAD_CONTEXT, memory_free_sync(nullptr, mem));
  EXPECT_STATUS(M_DRIVER_STATUS_BAD_MEMORY,
                memory_unwrap(ctx, nullptr, nullptr));
  EXPECT_STATUS(M_DRIVER_STATUS_BAD_MEMORY,
                memory_property(nullptr, nullptr, nullptr));
  EXPECT_STATUS(M_DRIVER_STATUS_BAD_MEMORY,
                copy_to_device_sync(ctx, &nullMemoryView, host));
  EXPECT_STATUS(M_DRIVER_STATUS_BAD_MEMORY,
                copy_to_device_sync(ctx, nullptr, host));

  EXPECT_STATUS(M_DRIVER_STATUS_BAD_QUEUE, queue_destroy(ctx, nullptr));
  EXPECT_STATUS(M_DRIVER_STATUS_BAD_QUEUE, queue_synchronize(nullptr));
  EXPECT_STATUS(M_DRIVER_STATUS_BAD_FUNCTION,
                queue_execute(queue, nullptr, &config, nullptr, nullptr, 0));
  EXPECT_STATUS(M_DRIVER_STATUS_BAD_EVENT, queue_record_event(queue, nullptr));
  M_driver_event_t nullEvents[1] = {nullptr};
  EXPECT_STATUS(M_DRIVER_STATUS_BAD_EVENT,
                queue_wait_for_events(queue, nullEvents, 1));

  EXPECT_STATUS(M_DRIVER_STATUS_BAD_CONTEXT,
                event_create(nullptr, M_DRIVER_EVENT_FLAG_NONE, nullptr));
  EXPECT_STATUS(M_DRIVER_STATUS_BAD_CONTEXT,
                event_create(nullptr, kUnknownEventFlag, &eventOut));
  EXPECT_STATUS(M_DRIVER_STATUS_BAD_EVENT,
                is_event_ready(ctx, nullptr, nullptr));

  EXPECT_STATUS(M_DRIVER_STATUS_BAD_BUNDLE,
                bundle_load(ctx, nullptr, nullptr, &bundleOut));
  EXPECT_STATUS(M_DRIVER_STATUS_BAD_BUNDLE,
                bundle_load(ctx, nullptr, nullptr, nullptr));
  EXPECT_STATUS(M_DRIVER_STATUS_BAD_BUNDLE, bundle_unload(ctx, nullptr));
  EXPECT_STATUS(M_DRIVER_STATUS_BAD_BUNDLE,
                function_load(ctx, nullptr, "kernel", 6, nullptr));
  EXPECT_STATUS(M_DRIVER_STATUS_BAD_FUNCTION,
                function_property(ctx, nullptr, nullptr, nullptr));
}

TEST_F(TTMojoDriverStubTest, StubsRejectNullOutPointersAndBadArguments) {
  constexpr M_driver_status_t I = M_DRIVER_STATUS_INVALID_ARG;

  EXPECT_STATUS(I, context_create(dev, nullptr));
  EXPECT_STATUS(I, context_get_current_driver_context(ctx, nullptr));
  EXPECT_STATUS(I, context_memory_info(ctx, &u64Out, nullptr));
  EXPECT_STATUS(I, copy_from_device_sync(ctx, nullptr, &view));
  EXPECT_STATUS(I, fill_sync(ctx, &view, 0, 3));

  EXPECT_STATUS(I, memory_alloc_pinned(ctx, 64, nullptr));
  EXPECT_STATUS(I, memory_wrap(ctx, 0x1000, 64, false, nullptr));
  EXPECT_STATUS(I, memory_wrap(ctx, /*address=*/0, 64, false, &memOut));
  EXPECT_STATUS(I, memory_unwrap(ctx, mem, nullptr));
  EXPECT_STATUS(I, memory_property(mem, nullptr, &u64Out));

  EXPECT_STATUS(I, queue_create(ctx, nullptr));
  EXPECT_STATUS(I, queue_execute(queue, func, nullptr, nullptr, nullptr, 0));
  EXPECT_STATUS(I, queue_execute(queue, func, &config, nullptr, nullptr, 1));
  EXPECT_STATUS(I, queue_wait_for_events(queue, nullptr, 1));
  EXPECT_STATUS(I, queue_is_stream(queue, nullptr));
  EXPECT_STATUS(I, queue_launch_host_func(queue, nullptr, nullptr));
  EXPECT_STATUS(I, queue_fill(queue, &view, 0, 3));

  EXPECT_STATUS(I, event_create(ctx, M_DRIVER_EVENT_FLAG_NONE, nullptr));
  EXPECT_STATUS(I, event_create(ctx, kUnknownEventFlag, &eventOut));
  EXPECT_STATUS(
      I, event_create(ctx, M_DRIVER_EVENT_FLAG_CPU_VISIBLE | kUnknownEventFlag,
                      &eventOut));
  // Write raw bits to avoid constructing an invalid C++ enum.
  M_driver_queue_execute_config_t badModeConfig{};
  int badMode = 7;
  std::memcpy(&badModeConfig.mode, &badMode, sizeof(badMode));
  EXPECT_STATUS(
      I, queue_execute(queue, func, &badModeConfig, nullptr, nullptr, 0));
  EXPECT_STATUS(I, is_event_ready(ctx, event, nullptr));

  EXPECT_STATUS(I, bundle_load(ctx, &staticBundle, nullptr, nullptr));

  EXPECT_STATUS(I, function_load(ctx, bundle, nullptr, 0, &funcOut));
}

// Check optional symbols before calling them.
TEST_F(TTMojoDriverStubTest, MemoryAsyncStubs) {
  if (!memory_async_group.present())
    GTEST_SKIP() << "plugin does not export the 'memory_async' group";

  EXPECT_STATUS(M_DRIVER_STATUS_UNIMPLEMENTED,
                memory_alloc_async(queue, 64, &memOut));
  EXPECT_STATUS(M_DRIVER_STATUS_UNIMPLEMENTED, memory_free_async(queue, mem));
  EXPECT_STATUS(M_DRIVER_STATUS_BAD_QUEUE,
                memory_alloc_async(nullptr, 64, nullptr));
}

TEST_F(TTMojoDriverStubTest, OccupancyStub) {
  if (!occupancy_group.present())
    GTEST_SKIP() << "plugin does not export the 'occupancy' group";

  EXPECT_STATUS(
      M_DRIVER_STATUS_UNIMPLEMENTED,
      function_occupancy_max_active_blocks(ctx, func, 128, 0, &i32Out));
  EXPECT_STATUS(
      M_DRIVER_STATUS_INVALID_ARG,
      function_occupancy_max_active_blocks(ctx, func, 128, 0, nullptr));
}

} // namespace
