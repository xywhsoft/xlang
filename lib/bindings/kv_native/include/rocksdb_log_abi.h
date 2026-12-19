#ifndef XLANG_ROCKSDB_LOG_ABI_H
#define XLANG_ROCKSDB_LOG_ABI_H

#include "rocksdb_columns_abi.h"
#include <rocksdb/c.h>

XL_ROCKS_API void *xl_rocksdb_log_new(size_t capacity, size_t max_bytes);
XL_ROCKS_API void xl_rocksdb_log_close(void *queue);
XL_ROCKS_API size_t xl_rocksdb_log_count(void *queue);
XL_ROCKS_API uint64_t xl_rocksdb_log_dropped(void *queue);
XL_ROCKS_API void xl_rocksdb_log_take(void *queue, int *level, size_t *original, xbytesview *out);
XL_ROCKS_API int xl_rocksdb_log_capture(rocksdb_options_t *options, void *queue, int level);
XL_ROCKS_API int xl_rocksdb_log_stderr(rocksdb_options_t *options, int level, const char *prefix);
XL_ROCKS_API int xl_rocksdb_log_copy(rocksdb_options_t *options, rocksdb_options_t *source);

#endif
