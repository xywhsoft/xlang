#ifndef XLANG_ROCKSDB_STORAGE_ABI_H
#define XLANG_ROCKSDB_STORAGE_ABI_H

#include "rocksdb_reads_abi.h"

typedef struct XlRocksRange {
    const char *start;
    size_t start_size;
    const char *limit;
    size_t limit_size;
} XlRocksRange;

XL_ROCKS_API void *xl_rocksdb_storage_retain_env(void *environment);
XL_ROCKS_API void xl_rocksdb_storage_adopt_env(void *database, void *environment);
XL_ROCKS_API void xl_rocksdb_storage_columns_env(void *operation, void *environment);
XL_ROCKS_API void xl_rocksdb_allocator_create(rocksdb_memory_allocator_t **out, void **failure);
XL_ROCKS_API void xl_rocksdb_consumers_db(rocksdb_memory_consumers_t *consumers, void *database);
XL_ROCKS_API void xl_rocksdb_consumers_usage(rocksdb_memory_consumers_t *consumers,
                                rocksdb_memory_usage_t **out, void **failure);
XL_ROCKS_API int xl_rocksdb_db_paths(rocksdb_options_t *options, const char *const *names, const uint64_t *sizes, size_t count);
XL_ROCKS_API int xl_rocksdb_cf_paths(rocksdb_options_t *options, const char *const *names, const uint64_t *sizes, size_t count);
XL_ROCKS_API void xl_rocksdb_range_sizes(void *database, void *column, int flags, const XlRocksRange *ranges, int count,
                            void **out, void **failure);
XL_ROCKS_API uint64_t xl_rocksdb_range_size(void *sizes, size_t index);
XL_ROCKS_API void xl_rocksdb_range_close(void *sizes);

#endif
