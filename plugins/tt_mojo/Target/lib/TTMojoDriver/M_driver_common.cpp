#include "HAL/M_driver_api.h"
#include "Target/lib/Support/StandardStatus.h"
#include "Target/lib/Support/Utils.h"

M_driver_status_t
M_driver_status_message([[maybe_unused]] M_driver_driver_t driver,
                        M_driver_status_t status, char *message_buffer,
                        int64_t message_buffer_size) {
  if (message_buffer == nullptr || message_buffer_size <= 0)
    return M_DRIVER_STATUS_ARGUMENT_OUT_OF_RANGE;

  if (status > 0)
    return M_DRIVER_STATUS_ARGUMENT_OUT_OF_RANGE;

  if (status > -M_DRIVER_NUM_STANDARD_STATUS_CODES) {
    M::Target::copyStatusMessage(message_buffer, message_buffer_size,
                                 standardStatusMessages[-status]);
    return M_DRIVER_STATUS_SUCCESS;
  }

  return M_DRIVER_STATUS_ARGUMENT_OUT_OF_RANGE;
}
