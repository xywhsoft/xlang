#ifndef XL_ROCKSDB_TRANSACTION_METRICS_H
#define XL_ROCKSDB_TRANSACTION_METRICS_H

#include <rocksdb/c.h>
#include <stdint.h>
#include <stddef.h>

typedef struct XlTxnMetrics {
    uint64_t id, keys, puts, entities, deletes, merges, elapsed;
    int state;
} XlTxnMetrics;

#ifdef __cplusplus
extern "C" {
#endif
int xl_visit_txn_locks(rocksdb_transactiondb_t *handle, size_t max_owners, size_t max_bytes,
                       int (*visit)(void *, const char *, size_t, uint32_t, int, uint64_t), void *context);
int xl_read_txn_metrics(rocksdb_transaction_t *txn, XlTxnMetrics *out);
int xl_undo_txn_read(rocksdb_transaction_t *txn, rocksdb_column_family_handle_t *column,
                     const char *key, size_t length);
int xl_txn_write_mode(rocksdb_transaction_t *txn, rocksdb_column_family_handle_t *column,
                      int mode, const char *key, size_t length, const char *data, size_t size,
                      int *code, int *subcode, void **detail);
typedef struct XlWideEntry {
    char *data;
    size_t name_size, value_size;
} XlWideEntry;

int xl_db_put_entity(rocksdb_t *db, rocksdb_column_family_handle_t *column, const rocksdb_writeoptions_t *options,
                     const char *key, size_t length, const XlWideEntry *items, size_t count,
                     int *code, int *subcode, void **detail);
int xl_db_read_entity(rocksdb_t *db, rocksdb_column_family_handle_t *column, const rocksdb_readoptions_t *options,
                      const char *key, size_t length,
                      int (*append)(void *, const char *, size_t, const char *, size_t), void *context,
                      int *code, int *subcode, void **detail);
int xl_txn_put_entity(rocksdb_transaction_t *txn, rocksdb_t *db, rocksdb_column_family_handle_t *column,
                      const char *key, size_t length, const XlWideEntry *items, size_t count, int untracked,
                      int *code, int *subcode, void **detail);
int xl_txn_read_entity(rocksdb_transaction_t *txn, rocksdb_t *db, rocksdb_column_family_handle_t *column,
                       const rocksdb_readoptions_t *options, const char *key, size_t length, int lock,
                       int (*append)(void *, const char *, size_t, const char *, size_t), void *context,
                       int *code, int *subcode, void **detail);
int xl_pop_txn_savepoint(rocksdb_transaction_t *txn);
int xl_put_txn_log_data(rocksdb_transaction_t *txn, const char *data, size_t length, size_t maximum);
int xl_txn_snapshot(rocksdb_transaction_t *txn, int action, uint64_t *sequence);
void *xl_txn_hold_snapshot(rocksdb_transaction_t *txn);
void xl_txn_drop_snapshot(void *hold);
void *xl_txn_defer_snapshot(rocksdb_transaction_t *txn);
int xl_txn_notice_read(void *notice, uint64_t *count, uint64_t *sequence);
void xl_txn_notice_close(void *notice);
int xl_txn_deadlock_detect(rocksdb_transaction_t *txn);
int xl_set_txn_timeout(rocksdb_transaction_t *txn, int64_t timeout_ms);
#ifdef __cplusplus
}
#endif

#endif
