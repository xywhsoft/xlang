#ifndef XLANG_ROCKSDB_TRANSACTIONS_ABI_H
#define XLANG_ROCKSDB_TRANSACTIONS_ABI_H

#include "rocksdb_columns_abi.h"
#include <rocksdb/c.h>

typedef int (*XlRocksLockVisitor)(void *context, const char *key, size_t length, uint32_t family,
                                  int exclusive, uint64_t owner);
XL_ROCKS_API int xl_rocksdb_txdb_locks(void *handle, size_t max_owners, size_t max_bytes,
                                       XlRocksLockVisitor visitor, void *context);
XL_ROCKS_API void xl_rocksdb_txdb_prepared(void *handle, void **out, size_t *count);
XL_ROCKS_API void *xl_rocksdb_prepared_take(void *handle, size_t index);
XL_ROCKS_API void xl_rocksdb_prepared_dispose(void *handle, size_t count);
XL_ROCKS_API int xl_rocksdb_txn_resolved(void *handle);
XL_ROCKS_API int xl_rocksdb_txn_metrics(void *handle, uint64_t *id, uint64_t *keys, uint64_t *puts,
                                        uint64_t *entities, uint64_t *deletes, uint64_t *merges,
                                        uint64_t *elapsed, int *state);
XL_ROCKS_API int xl_rocksdb_txn_undo_read(void *handle, void *column, const char *key, size_t length);
XL_ROCKS_API int xl_rocksdb_txn_write_mode(void *handle, void *column, int mode, const char *key, size_t length,
                                           const char *data, size_t size, int *code, int *subcode, void **detail);
XL_ROCKS_API void *xl_rocksdb_wide_create(void);
XL_ROCKS_API void xl_rocksdb_wide_close(void *row);
XL_ROCKS_API int xl_rocksdb_wide_add(void *row, const char *name, size_t name_size, const char *value, size_t value_size);
XL_ROCKS_API size_t xl_rocksdb_wide_count(void *row);
XL_ROCKS_API void xl_rocksdb_wide_part(void *row, size_t index, int value, xbytesview *out);
XL_ROCKS_API int xl_rocksdb_put_entity(void *handle, void *column, void *row, rocksdb_writeoptions_t *options,
                                      const char *key, size_t length, int *code, int *subcode, void **detail);
XL_ROCKS_API int xl_rocksdb_get_entity(void *handle, void *column, void *row, void *view,
                                      const char *key, size_t length, int *code, int *subcode, void **detail);
XL_ROCKS_API int xl_rocksdb_txn_entity(void *handle, void *column, void *row, int mode, int snapshot,
                                      const char *key, size_t length, int *code, int *subcode, void **detail);
XL_ROCKS_API int xl_rocksdb_txn_pop_savepoint(void *handle);
XL_ROCKS_API int xl_rocksdb_txn_log_data(void *handle, const char *data, size_t length);
XL_ROCKS_API int xl_rocksdb_txn_deadlock_detect(void *handle);
XL_ROCKS_API int xl_rocksdb_txn_snapshot(void *handle, int action, uint64_t *sequence);
XL_ROCKS_API void *xl_rocksdb_txn_hold_snapshot(void *handle);
XL_ROCKS_API void xl_rocksdb_txn_drop_snapshot(void *hold);
XL_ROCKS_API void *xl_rocksdb_txn_defer_snapshot(void *handle);
XL_ROCKS_API int xl_rocksdb_txn_notice_read(void *notice, uint64_t *count, uint64_t *sequence);
XL_ROCKS_API void xl_rocksdb_txn_notice_close(void *notice);
XL_ROCKS_API int xl_rocksdb_txn_timeout(void *handle, int64_t timeout_ms);
XL_ROCKS_API int xl_rocksdb_txn_recovered(void *handle);
XL_ROCKS_API int xl_rocksdb_locked_store(void *database);
XL_ROCKS_API void *xl_rocksdb_txdb_open(const char *path, int optimistic, int create, int exclusive, int sync, int create_columns, int64_t locks, size_t stripes, int64_t transaction_timeout, int64_t write_timeout, const char *const *names, int count);
XL_ROCKS_API void *xl_rocksdb_txdb_open_configured(const char *path, int optimistic, int create, int exclusive, int sync, int create_columns, int64_t locks, size_t stripes, int64_t transaction_timeout, int64_t write_timeout, int uint64_add, const char *const *names, int count);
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
XL_ROCKS_API void *xl_rocksdb_flush_columns_create(int count);
XL_ROCKS_API void xl_rocksdb_flush_column_set(void *list, int index, void *handle);
XL_ROCKS_API void xl_rocksdb_flush_columns_close(void *list);
XL_ROCKS_API void *xl_rocksdb_flush_columns(void *database, int wait, void *list, int count);
XL_ROCKS_API void xl_rocksdb_txn_commit_timestamp(void *handle, uint64_t timestamp);
XL_ROCKS_API void xl_rocksdb_txn_read_timestamp(void *handle, uint64_t timestamp);
XL_ROCKS_API int xl_rocksdb_txn_rebuild(void *handle, void *source, void **error);
XL_ROCKS_API void *xl_rocksdb_txn_index(void *handle);
XL_ROCKS_API void *xl_rocksdb_txn_rebuild_index(void *handle, void *source);
XL_ROCKS_API int xl_rocksdb_index_count(void *handle);
XL_ROCKS_API void xl_rocksdb_index_data(void *handle, xbytesview *out);
XL_ROCKS_API void *xl_rocksdb_index_get(void *handle, void *column, void *database, int with_db, const char *key, size_t length);
XL_ROCKS_API void *xl_rocksdb_merge(void *handle, void *column, const char *key, size_t key_length, const char *operand, size_t size);
XL_ROCKS_API void *xl_rocksdb_txn_merge(void *handle, void *column, const char *key, size_t key_length, const char *operand, size_t size);
XL_ROCKS_API int xl_rocksdb_batch_merge(void *handle, void *column, const char *key, size_t key_length, const char *operand, size_t size);

#endif
