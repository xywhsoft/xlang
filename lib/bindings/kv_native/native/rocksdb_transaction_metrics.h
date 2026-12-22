#ifndef XL_ROCKSDB_TRANSACTION_METRICS_H
#define XL_ROCKSDB_TRANSACTION_METRICS_H

#include <rocksdb/c.h>
#include <stdint.h>

typedef struct XlTxnMetrics {
    uint64_t id, keys, puts, entities, deletes, merges, elapsed;
    int state;
} XlTxnMetrics;

#ifdef __cplusplus
extern "C"
#endif
int xl_read_txn_metrics(rocksdb_transaction_t *txn, XlTxnMetrics *out);

#endif
