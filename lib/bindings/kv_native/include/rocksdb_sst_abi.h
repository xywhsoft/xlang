#ifndef XLANG_ROCKSDB_SST_ABI_H
#define XLANG_ROCKSDB_SST_ABI_H

#include "rocksdb_indexed_abi.h"

XL_ROCKS_API void *xl_rocksdb_sst_create(void);
XL_ROCKS_API void *xl_rocksdb_sst_custom(const char *name, XlRocksIndexCompare compare, void *context, const XlRocksIndexOwner *owner);
XL_ROCKS_API void *xl_rocksdb_sst_configure(void *handle, const char *settings);
XL_ROCKS_API int xl_rocksdb_sst_state(void *handle);
XL_ROCKS_API void xl_rocksdb_sst_close(void *handle);
XL_ROCKS_API void *xl_rocksdb_sst_open(void *handle, const char *name);
XL_ROCKS_API uint64_t xl_rocksdb_sst_size(void *handle);
XL_ROCKS_API void *xl_rocksdb_sst_put(void *handle, const char *key, size_t key_len, const char *value, size_t value_len);
XL_ROCKS_API void *xl_rocksdb_sst_add(void *handle, const char *key, size_t key_len, const char *value, size_t value_len);
XL_ROCKS_API void *xl_rocksdb_sst_merge(void *handle, const char *key, size_t key_len, const char *operand, size_t operand_len);
XL_ROCKS_API void *xl_rocksdb_sst_delete(void *handle, const char *key, size_t key_len);
XL_ROCKS_API void *xl_rocksdb_sst_delete_range(void *handle, const char *first, size_t first_len, const char *limit, size_t limit_len);
XL_ROCKS_API void *xl_rocksdb_sst_put_with_ts(void *handle, const char *key, size_t key_len, const char *timestamp, size_t timestamp_len, const char *value, size_t value_len);
XL_ROCKS_API void *xl_rocksdb_sst_delete_with_ts(void *handle, const char *key, size_t key_len, const char *timestamp, size_t timestamp_len);
XL_ROCKS_API void *xl_rocksdb_sst_finish(void *handle);
XL_ROCKS_API void *xl_rocksdb_ingest(void *handle, void *column, const char *const *files, int count, int move, int consistent, int global_seqno, int blocking_flush, int behind, int bottommost);
XL_ROCKS_API void *xl_rocksdb_put_at(void *handle, void *column, const char *key, size_t n, const char *ts, size_t width, const char *value, size_t size);
XL_ROCKS_API void *xl_rocksdb_single_delete_at(void *handle, void *column, const char *key, size_t n, const char *ts, size_t width);
XL_ROCKS_API void *xl_rocksdb_remove_at(void *handle, void *column, const char *key, size_t n, const char *ts, size_t width);
XL_ROCKS_API void *xl_rocksdb_get_at(void *handle, void *column, void *view, const char *key, size_t n, const char *ts, size_t width);
XL_ROCKS_API void xl_rocksdb_version_take_timestamp(void *handle, void **data, size_t *width);
XL_ROCKS_API void xl_rocksdb_version_close(void *handle);
XL_ROCKS_API void *xl_rocksdb_column_metadata(void *handle, void *column);
XL_ROCKS_API void xl_rocksdb_column_metadata_close(void *column);
XL_ROCKS_API void xl_rocksdb_column_metadata_info(void *column, uint64_t *size, size_t *count, size_t *levels);
XL_ROCKS_API void *xl_rocksdb_column_metadata_name(void *column);
XL_ROCKS_API void *xl_rocksdb_level_metadata(void *column, size_t index);
XL_ROCKS_API void xl_rocksdb_level_metadata_info(void *level, int *number, uint64_t *size, size_t *count);
XL_ROCKS_API void xl_rocksdb_level_metadata_close(void *level);
XL_ROCKS_API void *xl_rocksdb_sst_metadata(void *level, size_t index);
XL_ROCKS_API void xl_rocksdb_sst_metadata_close(void *file);
XL_ROCKS_API uint64_t xl_rocksdb_sst_metadata_size(void *file);
XL_ROCKS_API void *xl_rocksdb_sst_metadata_name(void *file);
XL_ROCKS_API void *xl_rocksdb_sst_metadata_directory(void *file);
XL_ROCKS_API void xl_rocksdb_sst_directory_free(void *path);
XL_ROCKS_API void xl_rocksdb_sst_metadata_key(void *file, int largest, void **data, size_t *length);

#ifdef _WIN32
XL_ROCKS_API void *xl_rocksdb_manager_create(void *environment);
XL_ROCKS_API void xl_rocksdb_manager_close(void *handle);
XL_ROCKS_API rocksdb_sst_file_manager_t *xl_rocksdb_manager_native(void *handle);
#endif
#endif
