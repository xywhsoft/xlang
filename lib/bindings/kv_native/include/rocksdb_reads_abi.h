#ifndef XLANG_ROCKSDB_READS_ABI_H
#define XLANG_ROCKSDB_READS_ABI_H

#include "rocksdb_columns_abi.h"
#include <rocksdb/c.h>

typedef struct XlRocksKey {
    const char *data;
    size_t length;
} XlRocksKey;

XL_ROCKS_API void xl_rocksdb_get_pinned(void *database, void *column, const char *key, size_t length, void **out, void **failure);
XL_ROCKS_API void xl_rocksdb_txn_get_pinned(void *handle, void *column, int snapshot, int for_update, int exclusive, const char *key, size_t length, void **out, void **failure);
XL_ROCKS_API void xl_rocksdb_pin_close(void *handle);
XL_ROCKS_API uint64_t xl_rocksdb_pin_size(void *handle);
XL_ROCKS_API void xl_rocksdb_pin_value(void *handle, xbytesview *out);
XL_ROCKS_API void *xl_rocksdb_buffer_new(size_t capacity);
XL_ROCKS_API void xl_rocksdb_buffer_close(void *buffer);
XL_ROCKS_API int xl_rocksdb_buffer_state(void *buffer);
XL_ROCKS_API uint64_t xl_rocksdb_buffer_size(void *buffer);
XL_ROCKS_API void xl_rocksdb_buffer_value(void *buffer, xbytesview *out);
XL_ROCKS_API void *xl_rocksdb_get_into(void *database, void *settings, void *column, void *buffer, const char *key, size_t length);
XL_ROCKS_API void *xl_rocksdb_multi_create(size_t count, int with_columns);
XL_ROCKS_API void xl_rocksdb_multi_family(void *handle, size_t index, void *column);
XL_ROCKS_API void xl_rocksdb_multi_close(void *handle);
XL_ROCKS_API int xl_rocksdb_multi_get(void *handle, void *database, void *transaction, int snapshot, int for_update, const XlRocksKey *keys, size_t count);
XL_ROCKS_API void *xl_rocksdb_multi_error(void *handle, size_t index);
XL_ROCKS_API void xl_rocksdb_multi_take(void *handle, size_t index, void **data, size_t *size);

XL_ROCKS_API void *xl_rocksdb_multi_create_at(size_t count, int with_columns);
XL_ROCKS_API int xl_rocksdb_multi_get_at(void *handle, void *database, void *view, const XlRocksKey *keys, size_t count, const char *ts, size_t width);
XL_ROCKS_API void xl_rocksdb_multi_take_timestamp(void *handle, size_t index, void **data, size_t *width);
#endif
