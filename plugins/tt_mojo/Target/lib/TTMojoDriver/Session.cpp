#include "Session.h"
#include <cstdio>
#include <cstdlib>
#include <dlfcn.h>

namespace Tensix {
namespace {
template <typename T>
bool loadSymbol(void *lib, T &symbol, const char *name) {
  symbol = reinterpret_cast<T>(dlsym(lib, name));
  if (!symbol)
    std::fprintf(stderr, "TT shim: missing %s\n", name);
  return symbol != nullptr;
}

std::shared_ptr<Session> createSession(const char *path) {
  void *lib = dlopen(path, RTLD_NOW | RTLD_LOCAL);
  if (!lib) {
    std::fprintf(stderr, "TT shim: %s\n", dlerror());
    return {};
  }
  auto s = std::make_shared<Session>();
  if (!loadSymbol(lib, s->tt_errorFn, "tt_error") ||
      !loadSymbol(lib, s->tt_openFn, "tt_open") ||
      !loadSymbol(lib, s->tt_closeFn, "tt_close") ||
      !loadSymbol(lib, s->tt_allocFn, "tt_alloc") ||
      !loadSymbol(lib, s->tt_freeFn, "tt_free") ||
      !loadSymbol(lib, s->tt_read_atFn, "tt_read_at") ||
      !loadSymbol(lib, s->tt_write_atFn, "tt_write_at") ||
      !loadSymbol(lib, s->tt_launchFn, "tt_launch") ||
      !loadSymbol(lib, s->tt_finishFn, "tt_finish"))
    return {};
  if (s->check(s->tt_openFn(0, &s->dev)))
    return {};
  return s;
}

} // namespace

std::shared_ptr<Session> Session::open() {
  const char *path = std::getenv("MODULAR_TT_SHIM");
  if (!path || !*path)
    return {};

  // Metalium shares one device across driver instances.
  static auto session = createSession(path);
  return session;
}

Session::~Session() {
  if (!dev)
    return;
  for (auto &[address, allocation] : buffers)
    check(tt_freeFn(dev, allocation.buffer));
  check(tt_closeFn(dev));
}

M_driver_status_t Session::check(int result) const {
  if (!result)
    return M_DRIVER_STATUS_SUCCESS;
  std::fprintf(stderr, "Metalium: %s\n", tt_errorFn());
  return M_DRIVER_STATUS_UNKNOWN_ERROR;
}

} // namespace Tensix
