#ifndef XLANG_ROCKSDB_INDEXED_ABI_H
#define XLANG_ROCKSDB_INDEXED_ABI_H

#include "rocksdb_columns_abi.h"
#include <rocksdb/c.h>
#include "rocksdb_reads_abi.h"

typedef int (*XlRocksIndexVisitor)(void *context, const char *key, size_t key_size,
                                  const char *value, size_t value_size, int kind, uint32_t column);

typedef struct {
    xrtownershipref reference;
    bool (*Hold)(const void *);
    bool (*Drop)(const void *);
} XlRocksIndexOwner;

typedef int (*XlRocksIndexCompare)(const char *a, size_t n, const char *b, size_t m, void *context);

XL_ROCKS_API void *xl_rocksdb_indexed_custom(size_t reserve, int overwrite, size_t maximum, size_t protection, XlRocksIndexCompare compare, void *context, const XlRocksIndexOwner *owner);
XL_ROCKS_API int xl_rocksdb_indexed_state(void *handle);
XL_ROCKS_API int xl_rocksdb_indexed_cursor_state(void *handle);
XL_ROCKS_API void *xl_rocksdb_indexed_create(size_t reserve, int overwrite, size_t maximum, size_t protection);
XL_ROCKS_API void xl_rocksdb_indexed_close(void *handle);
XL_ROCKS_API void *xl_rocksdb_indexed_native(void *handle);
XL_ROCKS_API void *xl_rocksdb_indexed_owner(void *handle);
XL_ROCKS_API void xl_rocksdb_indexed_clear(void *handle);
XL_ROCKS_API void xl_rocksdb_indexed_savepoint(void *handle);
XL_ROCKS_API void *xl_rocksdb_indexed_rollback(void *handle);
XL_ROCKS_API void *xl_rocksdb_indexed_write(void *db_handle, void *handle);
XL_ROCKS_API void *xl_rocksdb_indexed_get(void *handle, void *database, void *column, void *view, const char *key, size_t length);
#if defined(_WIN32)
XL_ROCKS_API void xl_rocksdb_indexed_pin(void *handle, void *database, void *column, void *view, const char *key, size_t length, void **out, void **failure);
#endif
XL_ROCKS_API void *xl_rocksdb_indexed_iterator(void *handle, void *database, void *column, void *view);
XL_ROCKS_API int xl_rocksdb_indexed_put(void *handle, void *column, const char *key, size_t length, const char *data, size_t size);
XL_ROCKS_API int xl_rocksdb_indexed_merge(void *handle, void *column, const char *key, size_t length, const char *data, size_t size);
XL_ROCKS_API int xl_rocksdb_indexed_delete(void *handle, void *column, const char *key, size_t length);
XL_ROCKS_API int xl_rocksdb_indexed_singledelete(void *handle, void *column, const char *key, size_t length);
XL_ROCKS_API int xl_rocksdb_indexed_log(void *handle, const char *data, size_t size);
XL_ROCKS_API int xl_rocksdb_indexed_putv(void *handle, void *column, const XlRocksKey *keys, int nkeys, const XlRocksKey *values, int nvalues);
XL_ROCKS_API int xl_rocksdb_indexed_mergev(void *handle, void *column, const XlRocksKey *keys, int nkeys, const XlRocksKey *values, int nvalues);
XL_ROCKS_API int xl_rocksdb_indexed_deletev(void *handle, void *column, const XlRocksKey *keys, int nkeys);
XL_ROCKS_API int xl_rocksdb_indexed_visit(void *handle, XlRocksIndexVisitor visitor, void *context);
XL_ROCKS_API void *xl_rocksdb_indexed_columns(int count);
XL_ROCKS_API int xl_rocksdb_indexed_column_set(void *list, int index, void *handle);
XL_ROCKS_API void xl_rocksdb_indexed_columns_close(void *list);
XL_ROCKS_API int xl_rocksdb_indexed_restore(void *handle, const char *data, size_t length, void *list, int count);
XL_ROCKS_API void *xl_rocksdb_indexed_update_timestamps(void *handle, const int *widths, int count, const char *stamp, size_t size);

#endif
