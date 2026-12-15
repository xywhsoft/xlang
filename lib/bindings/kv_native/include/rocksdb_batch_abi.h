#ifndef XLANG_ROCKSDB_BATCH_ABI_H
#define XLANG_ROCKSDB_BATCH_ABI_H

#include "rocksdb_indexed_abi.h"

XL_ROCKS_API void *xl_rocksdb_batch_configured(size_t reserve, size_t maximum, size_t protection, size_t timestamp_size);
XL_ROCKS_API int xl_rocksdb_batch_has_ranges(void *handle);
XL_ROCKS_API void xl_rocksdb_batch_data(void *handle, xbytesview *out);
XL_ROCKS_API int xl_rocksdb_batch_restore(const char *data, size_t size, void *mapping, int count, void **out);
XL_ROCKS_API int xl_rocksdb_batch_savepoint(void *handle);
XL_ROCKS_API void *xl_rocksdb_batch_rollback(void *handle);
XL_ROCKS_API void *xl_rocksdb_batch_pop(void *handle);
XL_ROCKS_API int xl_rocksdb_batch_log(void *handle, const char *blob, size_t length);
XL_ROCKS_API int xl_rocksdb_batch_single(void *handle, void *column, const char *key, size_t length);
XL_ROCKS_API int xl_rocksdb_batch_put_at(void *handle, void *column, const char *key, size_t length,
                                          const char *timestamp, size_t width, const char *value, size_t size);
XL_ROCKS_API int xl_rocksdb_batch_delete_at(void *handle, void *column, const char *key, size_t length,
                                          const char *timestamp, size_t width);
XL_ROCKS_API int xl_rocksdb_batch_singledelete_at(void *handle, void *column, const char *key, size_t length,
                                          const char *timestamp, size_t width);
XL_ROCKS_API int xl_rocksdb_batch_putv(void *handle, void *column, const XlRocksKey *keys, int nkeys,
                                          const XlRocksKey *values, int nvalues);
XL_ROCKS_API int xl_rocksdb_batch_mergev(void *handle, void *column, const XlRocksKey *keys, int nkeys,
                                          const XlRocksKey *values, int nvalues);
XL_ROCKS_API int xl_rocksdb_batch_deletev(void *handle, void *column, const XlRocksKey *keys, int nkeys);
XL_ROCKS_API int xl_rocksdb_batch_delete_rangev(void *handle, void *column, const XlRocksKey *keys, int nkeys,
                                          const XlRocksKey *values, int nvalues);
XL_ROCKS_API int xl_rocksdb_batch_visit(void *handle, XlRocksIndexVisitor visitor, void *context);
XL_ROCKS_API int xl_rocksdb_batch_timestamps(void *handle, const int *widths, int count,
                                          const char *stamp, size_t size, void **failure);
#endif
