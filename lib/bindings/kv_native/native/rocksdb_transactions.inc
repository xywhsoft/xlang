#include "../include/rocksdb_transactions_abi.h"

typedef struct {
    XlKvDatabase *db;
    rocksdb_transaction_t *native;
    rocksdb_readoptions_t *snapshot_read;
    XlRocksIterator *views;
    int prepared;
} XlRocksTransaction;

int xl_rocksdb_locked_store(void *database)
{
    return ((XlKvDatabase *)database)->transaction_db != NULL;
}

void *xl_rocksdb_txdb_open(const char *path, int optimistic, int create, int exclusive,
                          int sync, int create_columns, int64_t locks, size_t stripes,
                          int64_t transaction_timeout, int64_t write_timeout, const char *const *names, int count)
{
    if (count < 0 || (size_t)count > (SIZE_MAX - sizeof(XlRocksOpen)) / sizeof(void *)) return NULL;
    XlRocksOpen *operation = calloc(1, sizeof(*operation) + (size_t)count * sizeof(operation->handles[0]));
    if (!operation) return NULL;
    operation->count = count;
    XlKvDatabase *db = operation->database = allocate_database();
    rocksdb_options_t *options = rocksdb_options_create();
    rocksdb_transactiondb_options_t *txn = optimistic ? NULL : rocksdb_transactiondb_options_create();
    const rocksdb_options_t **columns = count ? malloc((size_t)count * sizeof(*columns)) : NULL;
    if (!db || !options || (!optimistic && !txn) || (count && !columns)) {
        xl_rocksdb_columns_dispose(operation);
        operation = NULL;
        goto done;
    }
    rocksdb_options_set_create_if_missing(options, create != 0);
    rocksdb_options_set_error_if_exists(options, exclusive != 0);
    rocksdb_options_set_create_missing_column_families(options, create_columns != 0);
    for (int i = 0; i < count; ++i) columns[i] = options;
    XlKvPath location = prepare_path(path, &db->status);
    if (location.text && optimistic) {
        db->optimistic_db = count
            ? rocksdb_optimistictransactiondb_open_column_families(options, location.text, count,
                  names, columns, operation->handles, &db->status.error)
            : rocksdb_optimistictransactiondb_open(options, location.text, &db->status.error);
        if (db->optimistic_db)
            db->database = rocksdb_optimistictransactiondb_get_base_db(db->optimistic_db);
    } else if (location.text) {
        rocksdb_transactiondb_options_set_max_num_locks(txn, locks);
        rocksdb_transactiondb_options_set_num_stripes(txn, stripes);
        rocksdb_transactiondb_options_set_transaction_lock_timeout(txn, transaction_timeout);
        rocksdb_transactiondb_options_set_default_lock_timeout(txn, write_timeout);
        db->transaction_db = count
            ? rocksdb_transactiondb_open_column_families(options, txn, location.text, count,
                  names, columns, operation->handles, &db->status.error)
            : rocksdb_transactiondb_open(options, txn, location.text, &db->status.error);
        if (db->transaction_db) db->database = rocksdb_transactiondb_get_base_db(db->transaction_db);
    }
    finish_path(location, &db->status);
    prepare_database_io(db, sync);
done:
    free(columns);
    if (options) rocksdb_options_destroy(options);
    if (txn) rocksdb_transactiondb_options_destroy(txn);
    return operation;
}

void *xl_rocksdb_txdb_put(void *handle, const char *key, size_t length, const char *data, size_t size)
{
    XlKvDatabase *db = handle;
    if (!db->transaction_db) return xl_rocksdb_put(db, key, length, data, size);
    char *err = NULL;
    rocksdb_transactiondb_put(db->transaction_db, db->write_options, key ? key : "", length,
                              data ? data : "", size, &err);
    return err;
}

void *xl_rocksdb_txdb_delete(void *handle, const char *key, size_t length)
{
    XlKvDatabase *db = handle;
    if (!db->transaction_db) return xl_rocksdb_remove(db, key, length);
    char *err = NULL;
    rocksdb_transactiondb_delete(db->transaction_db, db->write_options, key ? key : "", length, &err);
    return err;
}

void *xl_rocksdb_txdb_get(void *handle, const char *key, size_t length)
{
    XlKvDatabase *db = handle;
    if (!db->transaction_db) return xl_rocksdb_get(db, key, length);
    XlKvResult *result = calloc(1, sizeof(*result));
    if (!result) return NULL;
    result->data = rocksdb_transactiondb_get(db->transaction_db, db->read_options, key ? key : "", length,
                                              &result->length, &result->error);
    return result;
}

void *xl_rocksdb_txdb_property(void *handle, const char *name)
{
    XlKvDatabase *db = handle;
    return db->transaction_db ? rocksdb_transactiondb_property_value(db->transaction_db, name)
                              : rocksdb_optimistictransactiondb_property_value(db->optimistic_db, name);
}

int xl_rocksdb_txdb_property_int(void *handle, const char *name, uint64_t *value)
{
    XlKvDatabase *db = handle;
    *value = 0;
    return db->transaction_db ? rocksdb_transactiondb_property_int(db->transaction_db, name, value)
                              : rocksdb_optimistictransactiondb_property_int(db->optimistic_db, name, value);
}

void *xl_rocksdb_txn_begin(void *handle, int snapshot, int deadlock, int64_t timeout, int64_t expiration,
                           int64_t depth, size_t maximum, int skip_prepare)
{
    XlKvDatabase *db = handle;
    XlRocksTransaction *txn = calloc(1, sizeof(*txn));
    if (!txn) return NULL;
    if (db->optimistic_db) {
        rocksdb_optimistictransaction_options_t *settings = rocksdb_optimistictransaction_options_create();
        if (!settings) goto failed;
        rocksdb_optimistictransaction_options_set_set_snapshot(settings, snapshot != 0);
        txn->native = rocksdb_optimistictransaction_begin(db->optimistic_db, db->write_options, settings, NULL);
        rocksdb_optimistictransaction_options_destroy(settings);
    } else {
        rocksdb_transaction_options_t *settings = rocksdb_transaction_options_create();
        if (!settings) goto failed;
        rocksdb_transaction_options_set_set_snapshot(settings, snapshot != 0);
        rocksdb_transaction_options_set_deadlock_detect(settings, deadlock != 0);
        rocksdb_transaction_options_set_lock_timeout(settings, timeout);
        rocksdb_transaction_options_set_expiration(settings, expiration);
        rocksdb_transaction_options_set_deadlock_detect_depth(settings, depth);
        rocksdb_transaction_options_set_max_write_batch_size(settings, maximum);
        rocksdb_transaction_options_set_skip_prepare(settings, skip_prepare != 0);
        txn->native = rocksdb_transaction_begin(db->transaction_db, db->write_options, settings, NULL);
        rocksdb_transaction_options_destroy(settings);
    }
    if (!txn->native) goto failed;
    if (snapshot) {
        txn->snapshot_read = rocksdb_readoptions_create();
        if (!txn->snapshot_read) goto failed;
        const rocksdb_snapshot_t *view = rocksdb_transaction_get_snapshot(txn->native);
        if (!view) goto failed;
        /* The wrapper is allocated by the C API. The snapshot itself belongs
         * to the transaction. ReadOptions copies the borrowed inner pointer. */
        rocksdb_readoptions_set_snapshot(txn->snapshot_read, view);
        rocksdb_free((void *)view);
    }
    retain_rocks_database(db);
    txn->db = db;
    return txn;
failed:
    if (txn->snapshot_read) rocksdb_readoptions_destroy(txn->snapshot_read);
    if (txn->native) rocksdb_transaction_destroy(txn->native);
    free(txn);
    return NULL;
}

static void retire_transaction_views(XlRocksTransaction *txn)
{
    while (txn->views) {
        XlRocksIterator *view = txn->views;
        unlink_rocks_iterator(view);
        rocksdb_iter_destroy(view->native);
        view->native = NULL;
    }
}

void xl_rocksdb_txn_close(void *handle)
{
    XlRocksTransaction *txn = handle;
    if (!txn) return;
    retire_transaction_views(txn);
    if (txn->prepared) {
        char *error = NULL;
        rocksdb_transaction_rollback(txn->native, &error);
        if (error) rocksdb_free(error);
    }
    if (txn->snapshot_read) rocksdb_readoptions_destroy(txn->snapshot_read);
    rocksdb_transaction_destroy(txn->native);
    xl_rocksdb_close(txn->db);
    free(txn);
}

void *xl_rocksdb_txn_set_name(void *handle, const char *name, size_t size)
{
    char *error = NULL;
    rocksdb_transaction_set_name(((XlRocksTransaction *)handle)->native, name ? name : "", size, &error);
    return error;
}

void *xl_rocksdb_txn_name(void *handle)
{
    XlKvResult *result = calloc(1, sizeof(*result));
    if (!result) return NULL;
    result->data = rocksdb_transaction_get_name(((XlRocksTransaction *)handle)->native, &result->length);
    return result;
}

void *xl_rocksdb_txn_prepare(void *handle)
{
    XlRocksTransaction *txn = handle;
    char *error = NULL;
    retire_transaction_views(txn);
    rocksdb_transaction_prepare(txn->native, &error);
    if (!error) txn->prepared = 1;
    return error;
}

void *xl_rocksdb_txn_commit(void *handle)
{
    XlRocksTransaction *txn = handle;
    char *error = NULL;
    retire_transaction_views(txn);
    rocksdb_transaction_commit(txn->native, &error);
    if (!error) txn->prepared = 0;
    return error;
}

void *xl_rocksdb_txn_rollback(void *handle)
{
    XlRocksTransaction *txn = handle;
    char *error = NULL;
    retire_transaction_views(txn);
    rocksdb_transaction_rollback(txn->native, &error);
    if (!error) txn->prepared = 0;
    return error;
}

void xl_rocksdb_txn_savepoint(void *handle)
{
    rocksdb_transaction_set_savepoint(((XlRocksTransaction *)handle)->native);
}

void *xl_rocksdb_txn_rollback_savepoint(void *handle)
{
    XlRocksTransaction *txn = handle;
    char *error = NULL;
    retire_transaction_views(txn);
    rocksdb_transaction_rollback_to_savepoint(txn->native, &error);
    return error;
}

void *xl_rocksdb_txn_get(void *handle, void *column, int snapshot, const char *key, size_t length)
{
    XlRocksTransaction *txn = handle;
    XlRocksFamily *family = column;
    const rocksdb_readoptions_t *read = snapshot ? txn->snapshot_read : txn->db->read_options;
    XlKvResult *result = calloc(1, sizeof(*result));
    if (!result) return NULL;
    result->data = family
        ? rocksdb_transaction_get_cf(txn->native, read, family->native, key ? key : "", length,
                                     &result->length, &result->error)
        : rocksdb_transaction_get(txn->native, read, key ? key : "", length, &result->length, &result->error);
    return result;
}

void *xl_rocksdb_txn_get_for_update(void *handle, void *column, int snapshot, int exclusive,
                                   const char *key, size_t length)
{
    XlRocksTransaction *txn = handle;
    XlRocksFamily *family = column;
    const rocksdb_readoptions_t *read = snapshot ? txn->snapshot_read : txn->db->read_options;
    XlKvResult *result = calloc(1, sizeof(*result));
    if (!result) return NULL;
    result->data = family
        ? rocksdb_transaction_get_for_update_cf(txn->native, read, family->native, key ? key : "", length,
                                                &result->length, exclusive != 0, &result->error)
        : rocksdb_transaction_get_for_update(txn->native, read, key ? key : "", length, &result->length,
                                             exclusive != 0, &result->error);
    return result;
}

void *xl_rocksdb_txn_put(void *handle, void *column, const char *key, size_t length,
                         const char *data, size_t size)
{
    XlRocksTransaction *txn = handle;
    XlRocksFamily *family = column;
    char *error = NULL;
    if (family)
        rocksdb_transaction_put_cf(txn->native, family->native, key ? key : "", length,
                                   data ? data : "", size, &error);
    else rocksdb_transaction_put(txn->native, key ? key : "", length, data ? data : "", size, &error);
    return error;
}

void *xl_rocksdb_txn_delete(void *handle, void *column, const char *key, size_t length)
{
    XlRocksTransaction *txn = handle;
    XlRocksFamily *family = column;
    char *error = NULL;
    if (family) rocksdb_transaction_delete_cf(txn->native, family->native, key ? key : "", length, &error);
    else rocksdb_transaction_delete(txn->native, key ? key : "", length, &error);
    return error;
}

void *xl_rocksdb_txn_iterator(void *handle, void *column, int snapshot)
{
    XlRocksTransaction *txn = handle;
    XlRocksFamily *family = column;
    const rocksdb_readoptions_t *read = snapshot ? txn->snapshot_read : txn->db->read_options;
    XlRocksIterator *view = calloc(1, sizeof(*view));
    if (!view) return NULL;
    view->native = family ? rocksdb_transaction_create_iterator_cf(txn->native, read, family->native)
                          : rocksdb_transaction_create_iterator(txn->native, read);
    if (!view->native) {
        free(view);
        return NULL;
    }
    view->database = txn->db;
    retain_rocks_database(txn->db);
    view->family = family;
    if (family) atomic_fetch_add_explicit(&family->references, 1, memory_order_relaxed);
    view->previous = &txn->views;
    view->next = txn->views;
    if (view->next) view->next->previous = &view->next;
    txn->views = view;
    return view;
}

int xl_rocksdb_txn_iterator_live(void *handle)
{
    return ((XlRocksIterator *)handle)->native != NULL;
}
