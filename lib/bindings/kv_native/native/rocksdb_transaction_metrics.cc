#include "rocksdb_transaction_metrics.h"
#include <rocksdb/utilities/transaction.h>
#include <rocksdb/version.h>

// Both pinned db/c.cc implementations store one borrowed Transaction pointer.
// Only use this layout with the exact headers and runtime checked at staging.
#ifdef _WIN32
static_assert(ROCKSDB_MAJOR == 11 && ROCKSDB_MINOR == 1 && ROCKSDB_PATCH == 1);
#else
static_assert(ROCKSDB_MAJOR == 9 && ROCKSDB_MINOR == 11 && ROCKSDB_PATCH == 2);
#endif

using ROCKSDB_NAMESPACE::Transaction;
struct rocksdb_transaction_t { Transaction *rep; };
struct rocksdb_column_family_handle_t {
    ROCKSDB_NAMESPACE::ColumnFamilyHandle *rep;
    bool immortal;
};

static_assert(Transaction::STARTED == 0 && Transaction::AWAITING_PREPARE == 1 &&
              Transaction::PREPARED == 2 && Transaction::AWAITING_COMMIT == 3 &&
              Transaction::COMMITTED == 4 && Transaction::AWAITING_ROLLBACK == 5 &&
              Transaction::ROLLEDBACK == 6 && Transaction::LOCKS_STOLEN == 7);

extern "C" int xl_read_txn_metrics(rocksdb_transaction_t *handle, XlTxnMetrics *out)
{
    if (!handle || !handle->rep || !out) return 0;
    const Transaction &txn = *handle->rep;
    try {
        *out = {txn.GetID(), txn.GetNumKeys(), txn.GetNumPuts(), txn.GetNumPutEntities(),
                txn.GetNumDeletes(), txn.GetNumMerges(), txn.GetElapsedTime(), txn.GetState()};
        return 1;
    } catch (...) {
        return 0;
    }
}

extern "C" int xl_undo_txn_read(rocksdb_transaction_t *handle, rocksdb_column_family_handle_t *column,
                                const char *key, size_t length)
{
    if (!handle || !handle->rep || (column && !column->rep) || (!key && length)) return 0;
    try {
        ROCKSDB_NAMESPACE::Slice bytes(key ? key : "", length);
        if (column) handle->rep->UndoGetForUpdate(column->rep, bytes);
        else handle->rep->UndoGetForUpdate(bytes);
        return 1;
    } catch (...) {
        return 0;
    }
}

extern "C" int xl_set_txn_timeout(rocksdb_transaction_t *handle, int64_t timeout_ms)
{
    // The lock manager stores the timeout in microseconds.
    if (!handle || !handle->rep || timeout_ms < -1 || timeout_ms > INT64_MAX / 1000) return 0;
    try {
        handle->rep->SetLockTimeout(timeout_ms);
        return 1;
    } catch (...) {
        return 0;
    }
}
