#pragma once
#include "HAL/M_driver_api.h"
#include "plugins/tt_mojo/common/Bundle.h"
#include "plugins/tt_mojo/shim/tt_shim.h"
#include <map>
#include <memory>
#include <mutex>
#include <string>

namespace Tensix { // NOLINT(readability-identifier-naming)
struct Allocation {
  uint64_t bytes;
  tt_buf *buffer;
};

struct Session {
  static std::shared_ptr<Session> open();
  ~Session();
  M_driver_status_t check(int result) const;

  // Hold the lock across allocation lookups and the entire Metalium call.
  std::mutex mutex;
  std::map<uint64_t, Allocation> buffers;
  uint64_t nextAddress = 4096;
  tt_dev *dev = nullptr;
  decltype(&tt_error) tt_errorFn = nullptr;
  decltype(&tt_open) tt_openFn = nullptr;
  decltype(&tt_close) tt_closeFn = nullptr;
  decltype(&tt_alloc) tt_allocFn = nullptr;
  decltype(&tt_free) tt_freeFn = nullptr;
  decltype(&tt_read_at) tt_read_atFn = nullptr;
  decltype(&tt_write_at) tt_write_atFn = nullptr;
  decltype(&tt_launch) tt_launchFn = nullptr;
  decltype(&tt_finish) tt_finishFn = nullptr;
};
} // namespace Tensix

struct M_driver_context {
  std::shared_ptr<Tensix::Session> session;
};
struct M_driver_queue {
  M_driver_context_t context;
};
struct M_driver_memory {
  M_driver_context_t context;
  uint64_t address;
  uint64_t bytes;
};
struct M_driver_runtime_bundle {
  M_driver_context_t context;
  Tensix::Bundle program;
};
struct M_driver_function {
  M_driver_runtime_bundle bundle;
};
