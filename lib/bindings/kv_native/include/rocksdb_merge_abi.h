#ifndef XLANG_ROCKSDB_MERGE_ABI_H
#define XLANG_ROCKSDB_MERGE_ABI_H

#include "rocksdb_columns_abi.h"
#include <rocksdb/c.h>

#ifdef __cplusplus
extern "C" {
#endif

XL_ROCKS_API void *xl_rocksdb_merge_new(int mode, const void *separator, size_t size);
XL_ROCKS_API void xl_rocksdb_merge_close(void *handle);
XL_ROCKS_API int xl_rocksdb_merge_worker(void *handle, void *config);
XL_ROCKS_API int xl_rocksdb_merge_attach(void *handle, rocksdb_options_t *options);
XL_ROCKS_API void xl_rocksdb_merge_stats(void *handle, uint64_t *full, uint64_t *partial, uint64_t *failures);

#ifdef __cplusplus
}
#endif
#endif
