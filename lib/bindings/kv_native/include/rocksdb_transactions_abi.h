#ifndef XLANG_ROCKSDB_TRANSACTIONS_ABI_H
#define XLANG_ROCKSDB_TRANSACTIONS_ABI_H

#include "rocksdb_columns_abi.h"
#include <rocksdb/c.h>

XL_ROCKS_API int xl_rocksdb_locked_store(void *database);
XL_ROCKS_API void *xl_rocksdb_txdb_open(const char *path, int optimistic, int create, int exclusive, int sync, int create_columns, int64_t locks, size_t stripes, int64_t transaction_timeout, int64_t write_timeout, const char *const *names, int count);
XL_ROCKS_API void *xl_rocksdb_txdb_put(void *handle, const char *key, size_t length, const char *data, size_t size);
XL_ROCKS_API void *xl_rocksdb_txdb_delete(void *handle, const char *key, size_t length);
XL_ROCKS_API void *xl_rocksdb_txdb_get(void *handle, const char *key, size_t length);
XL_ROCKS_API void *xl_rocksdb_txdb_property(void *handle, const char *name);
XL_ROCKS_API int xl_rocksdb_txdb_property_int(void *handle, const char *name, uint64_t *value);
XL_ROCKS_API void *xl_rocksdb_txn_begin(void *handle, int snapshot, int deadlock, int64_t timeout, int64_t expiration, int64_t depth, size_t maximum, int skip_prepare);
XL_ROCKS_API void xl_rocksdb_txn_close(void *handle);
XL_ROCKS_API void *xl_rocksdb_txn_set_name(void *handle, const char *name, size_t size);
XL_ROCKS_API void *xl_rocksdb_txn_name(void *handle);
XL_ROCKS_API void *xl_rocksdb_txn_prepare(void *handle);
XL_ROCKS_API void *xl_rocksdb_txn_commit(void *handle);
XL_ROCKS_API void *xl_rocksdb_txn_rollback(void *handle);
XL_ROCKS_API void xl_rocksdb_txn_savepoint(void *handle);
XL_ROCKS_API void *xl_rocksdb_txn_rollback_savepoint(void *handle);
XL_ROCKS_API void *xl_rocksdb_txn_get(void *handle, void *column, int snapshot, const char *key, size_t length);
XL_ROCKS_API void *xl_rocksdb_txn_get_for_update(void *handle, void *column, int snapshot, int exclusive, const char *key, size_t length);
XL_ROCKS_API void *xl_rocksdb_txn_put(void *handle, void *column, const char *key, size_t length, const char *data, size_t size);
XL_ROCKS_API void *xl_rocksdb_txn_delete(void *handle, void *column, const char *key, size_t length);
XL_ROCKS_API void *xl_rocksdb_txn_iterator(void *handle, void *column, int snapshot);
XL_ROCKS_API int xl_rocksdb_txn_iterator_live(void *handle);

#endif
