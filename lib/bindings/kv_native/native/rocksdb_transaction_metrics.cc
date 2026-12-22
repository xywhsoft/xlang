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
