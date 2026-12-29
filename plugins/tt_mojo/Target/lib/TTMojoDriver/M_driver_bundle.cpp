#include "HAL/M_driver_bundle.h"
#include "Session.h"
#include "plugins/tt_mojo/common/Bundle.h"

M_driver_status_t
M_driver_bundle_load(M_driver_context_t context,
                     M_driver_static_bundle_t bundle,
                     M_driver_bundle_compilation_options_t /*opts*/,
                     M_driver_runtime_bundle_t *runtime_bundle) {
  if (context == nullptr)
    return M_DRIVER_STATUS_BAD_CONTEXT;
  if (bundle == nullptr)
    return M_DRIVER_STATUS_BAD_BUNDLE;
  if (runtime_bundle == nullptr)
    return M_DRIVER_STATUS_INVALID_ARG;
  const auto &data = bundle->mapped_data;
  if (!data.data || !data.size || data.size > 65536)
    return M_DRIVER_STATUS_BAD_BUNDLE;
  tensix::Bundle program;
  if (!tensix::decode({data.data, data.size}, program))
    return M_DRIVER_STATUS_BAD_BUNDLE;
  *runtime_bundle = new M_driver_runtime_bundle{context, std::move(program)};
  return 0;
}

M_driver_status_t M_driver_bundle_unload(M_driver_context_t context,
                                         M_driver_runtime_bundle_t bundle) {
  if (context == nullptr)
    return M_DRIVER_STATUS_BAD_CONTEXT;
  if (bundle == nullptr)
    return M_DRIVER_STATUS_BAD_BUNDLE;
  if (bundle->context != context)
    return M_DRIVER_STATUS_BAD_BUNDLE;
  delete bundle;
  return 0;
}
