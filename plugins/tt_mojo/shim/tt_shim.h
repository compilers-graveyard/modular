#pragma once
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct tt_dev tt_dev;
typedef struct tt_buf tt_buf;

// All calls block and return 0 on success. Serialize access to each device.
const char *tt_error(void);
int tt_open(int id, tt_dev **out);
int tt_close(tt_dev *dev);
int tt_memory_info(tt_dev *dev, uint64_t *available, uint64_t *total);
int tt_alloc(tt_dev *dev, size_t bytes, size_t page_bytes, tt_buf **out);
int tt_free(tt_dev *dev, tt_buf *buf);
uint64_t tt_buf_addr(tt_buf *buf);
int tt_write(tt_dev *dev, tt_buf *buf, const void *src, size_t bytes);
int tt_read(tt_dev *dev, tt_buf *buf, void *dst, size_t bytes);
int tt_write_at(tt_dev *dev, tt_buf *buf, const void *src, size_t offset,
                size_t bytes);
int tt_read_at(tt_dev *dev, tt_buf *buf, void *dst, size_t offset,
               size_t bytes);
// The compiler supplies the three source strings. Buffers stay in Mojo
// argument order, and output identifies the destination of the LLVM store.
typedef struct tt_kernels {
  const char *reader;
  const char *compute;
  const char *writer;
  unsigned output;
  unsigned matmul;
  unsigned inputs;
} tt_kernels;
int tt_launch(tt_dev *d, const tt_kernels *kernels, tt_buf **buffers,
              uint32_t n);
int tt_finish(tt_dev *dev);

#ifdef __cplusplus
}
#endif
