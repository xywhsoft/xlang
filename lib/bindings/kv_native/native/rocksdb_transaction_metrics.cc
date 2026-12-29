#include "rocksdb_transaction_metrics.h"
#include <algorithm>
#include <rocksdb/iterator.h>
#include <rocksdb/wide_columns.h>
#include <memory>
#include <rocksdb/snapshot.h>
#include <cstdlib>
#include <cstring>
#include <rocksdb/utilities/transaction_db.h>
#include <rocksdb/utilities/transaction.h>
#include <rocksdb/utilities/write_batch_with_index.h>
#include <rocksdb/version.h>

// Borrow the SDK handles and inline options using the two pinned db/c.cc layouts.
// Only use this layout with the exact headers and runtime checked at staging.
#ifdef _WIN32
static_assert(ROCKSDB_MAJOR == 11 && ROCKSDB_MINOR == 1 && ROCKSDB_PATCH == 1);
#else
static_assert(ROCKSDB_MAJOR == 9 && ROCKSDB_MINOR == 11 && ROCKSDB_PATCH == 2);
#endif

using ROCKSDB_NAMESPACE::Transaction;
struct rocksdb_t { ROCKSDB_NAMESPACE::DB *rep; };
struct rocksdb_writeoptions_t { ROCKSDB_NAMESPACE::WriteOptions rep; };
struct rocksdb_transactiondb_t { ROCKSDB_NAMESPACE::TransactionDB *rep; };
struct rocksdb_transaction_t { Transaction *rep; };
struct rocksdb_column_family_handle_t {
    ROCKSDB_NAMESPACE::ColumnFamilyHandle *rep;
    bool immortal;
};

// Pinned db/c.cc stores the read options inline, before its slice storage.
struct rocksdb_readoptions_t {
    ROCKSDB_NAMESPACE::ReadOptions rep;
    ROCKSDB_NAMESPACE::Slice upper_bound, lower_bound, timestamp, iter_start_ts;
};

static_assert(Transaction::STARTED == 0 && Transaction::AWAITING_PREPARE == 1 &&
              Transaction::PREPARED == 2 && Transaction::AWAITING_COMMIT == 3 &&
              Transaction::COMMITTED == 4 && Transaction::AWAITING_ROLLBACK == 5 &&
              Transaction::ROLLEDBACK == 6 && Transaction::LOCKS_STOLEN == 7);

// The SDK takes its own copy under the lock manager's mutexes. Never call
// xlang while holding them. Check the entire snapshot before the first copy.
extern "C" int xl_visit_txn_locks(rocksdb_transactiondb_t *handle, size_t max_owners, size_t max_bytes,
                                   int (*visit)(void *, const char *, size_t, uint32_t, int, uint64_t),
                                   void *context)
{
    if (!handle || !handle->rep || !visit) return -1;
    try {
        const auto locks = handle->rep->GetLockStatusData();
        for (const auto &entry : locks) {
            const auto &info = entry.second;
            size_t owners = info.ids.size();
            if (!owners) continue;
            if (owners > max_owners || info.key.size() > max_bytes / owners) return -2;
            max_owners -= owners;
            max_bytes -= info.key.size() * owners;
        }
        for (const auto &entry : locks) {
            const auto &info = entry.second;
            for (auto id : info.ids) {
                int code = visit(context, info.key.data(), info.key.size(), entry.first, info.exclusive, id);
                if (code != 0) return code;
            }
        }
        return 0;
    } catch (...) {
        return -1;
    }
}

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

// The Windows C library does not export Status::ToString. Read the public
// status fields while they are alive and hand back an independent message.
static int write_result(const ROCKSDB_NAMESPACE::Status &status, int *code, int *subcode, void **detail)
{
    *code = static_cast<int>(status.code());
    *subcode = static_cast<int>(status.subcode());
    if (!status.ok() && status.getState()) {
        size_t bytes = std::strlen(status.getState()) + 1;
        *detail = std::malloc(bytes);
        if (*detail) std::memcpy(*detail, status.getState(), bytes);
    }
    return 1;
}

extern "C" int xl_txn_write_mode(rocksdb_transaction_t *handle, rocksdb_column_family_handle_t *column,
                                  int mode, const char *key, size_t length, const char *data, size_t size,
                                  int *code, int *subcode, void **detail)
{
    if (!code || !subcode || !detail) return 0;
    *code = *subcode = 0;
    *detail = nullptr;
    if (!handle || !handle->rep || (column && !column->rep) || (!key && length) ||
        (!data && size) || length > UINT32_MAX || size > UINT32_MAX) return 0;
    try {
        auto &txn = *handle->rep;
        auto *cf = column ? column->rep : nullptr;
        ROCKSDB_NAMESPACE::Slice k(key ? key : "", length), v(data ? data : "", size);
        // Use Transaction, not its mutable write batch. The pessimistic
        // implementation still needs to acquire locks on untracked writes.
        switch (mode) {
        case 1: return write_result(cf ? txn.SingleDelete(cf, k) : txn.SingleDelete(k), code, subcode, detail);
        case 2: return write_result(cf ? txn.PutUntracked(cf, k, v) : txn.PutUntracked(k, v), code, subcode, detail);
        case 3: return write_result(cf ? txn.MergeUntracked(cf, k, v) : txn.MergeUntracked(k, v), code, subcode, detail);
        case 4: return write_result(cf ? txn.DeleteUntracked(cf, k) : txn.DeleteUntracked(k), code, subcode, detail);
        case 5: return write_result(cf ? txn.SingleDeleteUntracked(cf, k) : txn.SingleDeleteUntracked(k),
                                    code, subcode, detail);
        default: return 0;
        }
    } catch (...) {
        return 0;
    }
}

static bool make_wide_columns(const XlWideEntry *items, size_t count, ROCKSDB_NAMESPACE::WideColumns &columns)
{
    using namespace ROCKSDB_NAMESPACE;
    columns.reserve(count);
    for (size_t i = 0; i < count; ++i) {
        const auto &item = items[i];
        columns.emplace_back(Slice(item.data, item.name_size), Slice(item.data + item.name_size, item.value_size));
    }
    // Reject duplicates before acquiring locks or advancing a deferred snapshot.
    std::sort(columns.begin(), columns.end(), [](const WideColumn &a, const WideColumn &b) {
        return a.name().compare(b.name()) < 0;
    });
    for (size_t i = 1; i < count; ++i)
        if (columns[i - 1].name() == columns[i].name()) return false;
    return true;
}

static int read_wide_columns(ROCKSDB_NAMESPACE::Iterator *it, const ROCKSDB_NAMESPACE::Slice &k,
                             int (*append)(void *, const char *, size_t, const char *, size_t), void *context,
                             int *code, int *subcode, void **detail)
{
    if (!it) return 0;
    it->Seek(k);
    const auto status = it->status();
    if (!status.ok()) return write_result(status, code, subcode, detail);
    if (!it->Valid() || it->key() != k) return 2;
    for (const auto &entry : it->columns()) {
        int result = append(context, entry.name().data(), entry.name().size(),
                            entry.value().data(), entry.value().size());
        if (result != 1) return result;
    }
    return 1;
}

extern "C" int xl_db_put_entity(rocksdb_t *db, rocksdb_column_family_handle_t *column,
                                const rocksdb_writeoptions_t *options, const char *key, size_t length,
                                const XlWideEntry *items, size_t count, int *code, int *subcode, void **detail)
{
    using namespace ROCKSDB_NAMESPACE;
    if (!db || !db->rep || !options || (count && !items)) return 0;
    try {
        auto *cf = column ? column->rep : db->rep->DefaultColumnFamily();
        if (!cf) return 0;
        WideColumns columns;
        if (!make_wide_columns(items, count, columns)) return -1;
        const Status status = db->rep->PutEntity(options->rep, cf, Slice(key ? key : "", length), columns);
        return write_result(status, code, subcode, detail);
    } catch (...) {
        return 0;
    }
}

extern "C" int xl_db_read_entity(rocksdb_t *db, rocksdb_column_family_handle_t *column,
                                 const rocksdb_readoptions_t *options, const char *key, size_t length,
                                 int (*append)(void *, const char *, size_t, const char *, size_t), void *context,
                                 int *code, int *subcode, void **detail)
{
    using namespace ROCKSDB_NAMESPACE;
    if (!db || !db->rep || !options || !append) return 0;
    try {
        auto *cf = column ? column->rep : db->rep->DefaultColumnFamily();
        if (!cf) return 0;
        ReadOptions read = options->rep;
        read.total_order_seek = true;
        std::unique_ptr<Iterator> it(db->rep->NewIterator(read, cf));
        return read_wide_columns(it.get(), Slice(key ? key : "", length), append, context, code, subcode, detail);
    } catch (...) {
        return 0;
    }
}

extern "C" int xl_txn_put_entity(rocksdb_transaction_t *txn, rocksdb_t *db, rocksdb_column_family_handle_t *column,
                                 const char *key, size_t length, const XlWideEntry *items, size_t count, int untracked,
                                 int *code, int *subcode, void **detail)
{
    using namespace ROCKSDB_NAMESPACE;
    if (!txn || !txn->rep || !db || (column && !column->rep) || (count && !items)) return 0;
    try {
        WideColumns columns;
        if (!make_wide_columns(items, count, columns)) return -1;

        std::unique_ptr<rocksdb_column_family_handle_t, decltype(&rocksdb_column_family_handle_destroy)>
            owner(column ? nullptr : rocksdb_get_default_column_family_handle(db), rocksdb_column_family_handle_destroy);
        if (!column) column = owner.get();
        if (!column || !column->rep) return 0;
        Slice k(key ? key : "", length);
        const Status status = untracked ? txn->rep->PutEntityUntracked(column->rep, k, columns)
                                        : txn->rep->PutEntity(column->rep, k, columns);
        return write_result(status, code, subcode, detail);
    } catch (...) {
        return 0;
    }
}

// The Windows runtime does not export Cleanable's constructor and destructor
// for PinnableWideColumns. A short-lived transaction iterator exposes the same
// columns, including pending writes. Seek alone is not an exact-key lookup.
extern "C" int xl_txn_read_entity(rocksdb_transaction_t *txn, rocksdb_t *db, rocksdb_column_family_handle_t *column,
                                  const rocksdb_readoptions_t *options, const char *key, size_t length, int lock,
                                  int (*append)(void *, const char *, size_t, const char *, size_t), void *context,
                                  int *code, int *subcode, void **detail)
{
    using namespace ROCKSDB_NAMESPACE;
    if (!txn || !txn->rep || !db || (column && !column->rep) || !options || !append) return 0;
    try {
        std::unique_ptr<rocksdb_column_family_handle_t, decltype(&rocksdb_column_family_handle_destroy)>
            owner(column ? nullptr : rocksdb_get_default_column_family_handle(db), rocksdb_column_family_handle_destroy);
        if (!column) column = owner.get();
        if (!column || !column->rep) return 0;
        Slice k(key ? key : "", length);
        if (lock) {
            // A null value requests only conflict tracking, even for a missing key.
            const auto status = txn->rep->GetForUpdate(options->rep, column->rep, k,
                                                       static_cast<std::string *>(nullptr), lock == 2);
            if (!status.ok()) return write_result(status, code, subcode, detail);
        }
        std::unique_ptr<Iterator> it(txn->rep->GetIterator(options->rep, column->rep));
        return read_wide_columns(it.get(), k, append, context, code, subcode, detail);
    } catch (...) {
        return 0;
    }
}

extern "C" int xl_pop_txn_savepoint(rocksdb_transaction_t *handle)
{
    if (!handle || !handle->rep) return 0;
    try {
        auto status = handle->rep->PopSavePoint();
        if (status.ok()) return 1;
        return status.IsNotFound() ? -1 : 0;
    } catch (...) {
        return 0;
    }
}

extern "C" int xl_put_txn_log_data(rocksdb_transaction_t *handle, const char *data,
                                  size_t length, size_t maximum)
{
    if (!handle || !handle->rep || (!data && length)) return 0;
    if (length > UINT32_MAX) return -2;
    try {
        // The SDK's void PutLogData discards the batch status and may assert
        // on overflow. Check one tag plus a varint32 length and the payload.
        // Borrow the underlying batch only for inspection. All writes must
        // go through Transaction to preserve its savepoints and lock tracker.
        auto *index = handle->rep->GetWriteBatch();
        auto *batch = index ? index->GetWriteBatch() : nullptr;
        if (!batch) return 0;
        size_t size = batch->GetDataSize();
        size_t record = length + 2;
        for (size_t n = length; n >= 128; n >>= 7) ++record;
        if (size > SIZE_MAX - record || (maximum && size + record > maximum)) return -1;
        handle->rep->PutLogData(ROCKSDB_NAMESPACE::Slice(data ? data : "", length));
        return batch->GetDataSize() == size + record ? 1 : 0;
    } catch (...) {
        return 0;
    }
}

// A transaction owns its snapshot. Never expose a borrowed pointer to xlang.
// Queries return 1 even for a snapshot at sequence zero. Absence returns 0.
extern "C" int xl_txn_snapshot(rocksdb_transaction_t *handle, int action, uint64_t *sequence)
{
    if (!sequence) return -1;
    *sequence = 0;
    if (!handle || !handle->rep) return -1;
    try {
        Transaction &txn = *handle->rep;
        switch (action) {
        case 0: break;
        case 1: txn.SetSnapshot(); break;
        case 2: txn.ClearSnapshot(); break;
        default: return -1;
        }
        const auto *snapshot = txn.GetSnapshot();
        if (!snapshot) return action == 1 ? -1 : 0;
        *sequence = snapshot->GetSequenceNumber();
        return 1;
    } catch (...) {
        return -1;
    }
}

namespace {
using SnapshotOwner = std::shared_ptr<const ROCKSDB_NAMESPACE::Snapshot>;

// The transaction and its savepoints can share a notifier. Rolling back a
// savepoint may arm it again, so keep a delivery count as well as the last
// sequence. Operations on one transaction are serialized by the caller.
struct SnapshotSignal final : ROCKSDB_NAMESPACE::TransactionNotifier {
    uint64_t count = 0;
    uint64_t sequence = 0;

    void SnapshotCreated(const ROCKSDB_NAMESPACE::Snapshot *snapshot) override
    {
        if (snapshot) {
            sequence = snapshot->GetSequenceNumber();
            ++count;
        }
    }
};
using Notice = std::shared_ptr<SnapshotSignal>;
}

// A deferred update may replace the transaction snapshot between acquiring
// locks and using ReadOptions. Keep the old snapshot alive through that read.
extern "C" void *xl_txn_hold_snapshot(rocksdb_transaction_t *handle)
{
    if (!handle || !handle->rep) return nullptr;
    try {
        auto owner = handle->rep->GetTimestampedSnapshot();
        if (!owner || owner.get() != handle->rep->GetSnapshot()) return nullptr;
        return new SnapshotOwner(std::move(owner));
    } catch (...) {
        return nullptr;
    }
}

extern "C" void xl_txn_drop_snapshot(void *hold)
{
    delete static_cast<SnapshotOwner *>(hold);
}

extern "C" void *xl_txn_defer_snapshot(rocksdb_transaction_t *handle)
{
    if (!handle || !handle->rep) return nullptr;
    try {
        auto notice = std::make_unique<Notice>(std::make_shared<SnapshotSignal>());
        handle->rep->SetSnapshotOnNextOperation(*notice);
        return notice.release();
    } catch (...) {
        return nullptr;
    }
}

extern "C" int xl_txn_notice_read(void *notice, uint64_t *count, uint64_t *sequence)
{
    if (!notice || !count || !sequence) return 0;
    const auto &signal = *static_cast<Notice *>(notice);
    *count = signal->count;
    *sequence = signal->sequence;
    return 1;
}

extern "C" void xl_txn_notice_close(void *notice)
{
    delete static_cast<Notice *>(notice);
}

extern "C" int xl_txn_deadlock_detect(rocksdb_transaction_t *handle)
{
    if (!handle || !handle->rep) return -1;
    try {
        return handle->rep->IsDeadlockDetect() ? 1 : 0;
    } catch (...) {
        return -1;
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
