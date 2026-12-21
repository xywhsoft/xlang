#ifndef XLANG_ROCKSDB_FILTER_ABI_H
#define XLANG_ROCKSDB_FILTER_ABI_H
#include "rocksdb_columns_abi.h"
#include <rocksdb/c.h>

#ifdef __cplusplus
extern "C" {
#endif

XL_ROCKS_API void *xl_rocksdb_filter_new(int manual, int full);
XL_ROCKS_API void xl_rocksdb_filter_close(void *handle);
XL_ROCKS_API int xl_rocksdb_filter_rule(void *handle, int action, int exact,
                                       const void *key, size_t key_size,
                                       int conditional, const void *value, size_t value_size,
                                       const void *replacement, size_t replacement_size);
XL_ROCKS_API int xl_rocksdb_filter_worker(void *handle, void *config);
XL_ROCKS_API int xl_rocksdb_filter_attach(void *handle, rocksdb_options_t *options);
XL_ROCKS_API void xl_rocksdb_filter_stats(void *handle, uint64_t *created, uint64_t *skipped,
                                         uint64_t *failures, uint64_t *checked,
                                         uint64_t *removed, uint64_t *replaced);

#ifdef __cplusplus
}
#endif
#endif
