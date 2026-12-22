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
int xl_read_txn_metrics(rocksdb_transaction_t *txn, XlTxnMetrics *out);
int xl_undo_txn_read(rocksdb_transaction_t *txn, rocksdb_column_family_handle_t *column,
                     const char *key, size_t length);
int xl_set_txn_timeout(rocksdb_transaction_t *txn, int64_t timeout_ms);
#ifdef __cplusplus
}
#endif

#endif
