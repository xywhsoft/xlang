#ifndef XLANG_ROCKSDB_OPTIONS_ABI_H
#define XLANG_ROCKSDB_OPTIONS_ABI_H

#include "rocksdb_reads_abi.h"

#ifdef _WIN32
typedef rocksdb_slice_t XlRocksScanKey;
#else
typedef struct XlRocksScanKey {
    const char *data;
    size_t size;
} XlRocksScanKey;
#endif

XL_ROCKS_API void *xl_rocksdb_read_create(void);
XL_ROCKS_API void xl_rocksdb_read_close(void *handle);
XL_ROCKS_API rocksdb_readoptions_t *xl_rocksdb_read_native(void *handle);
XL_ROCKS_API int xl_rocksdb_read_compatible(void *handle, void *database);
XL_ROCKS_API int xl_rocksdb_read_valid_range(void *handle);
XL_ROCKS_API void xl_rocksdb_read_snapshot(void *handle, void *view);
XL_ROCKS_API void xl_rocksdb_read_auto_readahead(void *handle, int enabled);
#ifndef _WIN32
XL_ROCKS_API void xl_rocksdb_read_managed(void *handle, int enabled);
#endif
XL_ROCKS_API int xl_rocksdb_read_lower(void *handle, int present, const char *data, size_t size);
XL_ROCKS_API int xl_rocksdb_read_upper(void *handle, int present, const char *data, size_t size);
XL_ROCKS_API int xl_rocksdb_read_timestamp(void *handle, int present, const char *data, size_t size);
XL_ROCKS_API int xl_rocksdb_read_start(void *handle, int present, const char *data, size_t size);
XL_ROCKS_API void *xl_rocksdb_read_unique(void *handle);
XL_ROCKS_API void *xl_rocksdb_get_with(void *handle, void *settings, void *column, const char *key, size_t n);
XL_ROCKS_API void xl_rocksdb_key_may_exist(void *handle, void *settings, void *column, const char *key, size_t n, int fetch, int *possible, int *found, void **data, size_t *size);
XL_ROCKS_API void xl_rocksdb_pinned_with(void *database, void *settings, void *column, const char *key, size_t length, void **out, void **failure);
XL_ROCKS_API int xl_rocksdb_multi_with(void *handle, void *database, void *settings, const XlRocksKey *keys, size_t count);
XL_ROCKS_API void *xl_rocksdb_iterator_with(void *database, void *settings, void *column);
XL_ROCKS_API void *xl_rocksdb_iterator_refresh(void *handle);
XL_ROCKS_API int xl_rocksdb_iterator_has_timestamp(void *handle);
XL_ROCKS_API void xl_rocksdb_iterator_timestamp(void *handle, xbytesview *out);
XL_ROCKS_API void xl_rocksdb_iterator_user_key(void *handle, xbytesview *out);
XL_ROCKS_API void xl_rocksdb_iterator_version(void *handle, uint64_t *sequence, int *kind);
XL_ROCKS_API void *xl_rocksdb_iterators_create(size_t count);
XL_ROCKS_API void xl_rocksdb_iterators_set(void *handle, size_t index, void *family);
XL_ROCKS_API void *xl_rocksdb_iterators_open(void *handle, void *database, void *settings);
XL_ROCKS_API void *xl_rocksdb_iterators_take(void *handle, size_t index, void *settings);
XL_ROCKS_API void xl_rocksdb_iterators_close(void *handle);
XL_ROCKS_API void *xl_rocksdb_pin_batch(void *database, void *settings, void *column, int sorted, const XlRocksScanKey *keys, size_t count);
XL_ROCKS_API void *xl_rocksdb_pin_batch_error(void *handle, size_t index);
XL_ROCKS_API void xl_rocksdb_pin_batch_take(void *handle, size_t index, void **pin, void **failure);
XL_ROCKS_API void xl_rocksdb_pin_batch_close(void *handle);
XL_ROCKS_API void *xl_rocksdb_put_with(void *database, rocksdb_writeoptions_t *options, void *column, const char *key, size_t n, const char *value, size_t size);
XL_ROCKS_API void *xl_rocksdb_merge_with(void *database, rocksdb_writeoptions_t *options, void *column, const char *key, size_t n, const char *value, size_t size);
XL_ROCKS_API void *xl_rocksdb_remove_with(void *database, rocksdb_writeoptions_t *options, void *column, const char *key, size_t n);
XL_ROCKS_API void *xl_rocksdb_single_delete(void *database, rocksdb_writeoptions_t *options, void *column, const char *key, size_t n);
XL_ROCKS_API void *xl_rocksdb_remove_range_with(void *database, rocksdb_writeoptions_t *options, void *column, const char *start, size_t n, const char *limit, size_t size);
XL_ROCKS_API int xl_rocksdb_write_with(void *database, rocksdb_writeoptions_t *options, void *operation, void **failure);
XL_ROCKS_API void *xl_rocksdb_indexed_write_with(void *database, rocksdb_writeoptions_t *options, void *operation);
#endif
