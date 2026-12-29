#include "../include/rocksdb_transactions_abi.h"

typedef struct XlRocksTransaction {
    XlKvDatabase *db;
    rocksdb_transaction_t *native;
    rocksdb_readoptions_t *snapshot_read;
    XlRocksIterator *views;
    int prepared;
    int recovered;
    int resolved;
    size_t max_batch_size;
    size_t handles;
    struct XlRocksTransaction *next;
    struct XlRocksTransaction **previous;
} XlRocksTransaction;

/* Different transactions may prepare concurrently. The list owns unresolved
 * recovered transactions, but only exported handles hold database references.
 * Access to any single transaction (including its aliases) must be serialized. */
static void lock_prepared(XlKvDatabase *db)
{
    while (atomic_exchange_explicit(&db->prepared_lock, 1, memory_order_acquire)) {}
}

static void unlock_prepared(XlKvDatabase *db)
{
    atomic_store_explicit(&db->prepared_lock, 0, memory_order_release);
}

static void register_prepared(XlRocksTransaction *txn)
{
    XlKvDatabase *db = txn->db;
    lock_prepared(db);
    txn->prepared = 1;
    txn->next = db->prepared;
    txn->previous = &db->prepared;
    if (txn->next) txn->next->previous = &txn->next;
    db->prepared = txn;
    unlock_prepared(db);
}

static void unlink_prepared(XlRocksTransaction *txn)
{
    *txn->previous = txn->next;
    if (txn->next) txn->next->previous = txn->previous;
    txn->previous = NULL;
    txn->next = NULL;
}

static void resolve_prepared(XlRocksTransaction *txn)
{
    if (!txn->prepared) return;
    lock_prepared(txn->db);
    unlink_prepared(txn);
    txn->prepared = 0;
    txn->resolved = 1;
    unlock_prepared(txn->db);
}

static void discard_recovered_handles(XlKvDatabase *db)
{
    /* Destroying a recovered handle unregisters it without writing a decision
     * to the log. A later open can still recover it. No reference is live. */
    while (db->prepared) {
        XlRocksTransaction *txn = db->prepared;
        db->prepared = txn->next;
        rocksdb_transaction_destroy(txn->native);
        free(txn);
    }
}

static int collect_recovered(XlKvDatabase *db)
{
    /* The C API creates owning wrappers around the same underlying pointers
     * on every enumeration. Collect exactly once, before exposing the DB. */
    size_t count = 0;
    rocksdb_transaction_t **items = rocksdb_transactiondb_get_prepared_transactions(db->transaction_db, &count);
    for (size_t i = 0; i < count; ++i) {
        XlRocksTransaction *txn = calloc(1, sizeof(*txn));
        if (!txn) {
            for (; i < count; ++i) rocksdb_transaction_destroy(items[i]);
            rocksdb_free(items);
            return 0;
        }
        txn->db = db;
        txn->native = items[i];
        txn->recovered = 1;
        register_prepared(txn);
    }
    if (items) rocksdb_free(items);
    return 1;
}

void xl_rocksdb_txdb_prepared(void *handle, void **out, size_t *count)
{
    XlKvDatabase *db = handle;
    *out = NULL;
    *count = 0;
    lock_prepared(db);
    for (XlRocksTransaction *txn = db->prepared; txn; txn = txn->next) ++*count;
    if (*count && *count <= SIZE_MAX / sizeof(XlRocksTransaction *)) {
        XlRocksTransaction **items = malloc(*count * sizeof(*items));
        if (items) {
            size_t i = 0;
            for (XlRocksTransaction *txn = db->prepared; txn; txn = txn->next) {
                items[i++] = txn;
                ++txn->handles;
                retain_rocks_database(db);
            }
            *out = items;
        }
    }
    unlock_prepared(db);
}

void *xl_rocksdb_prepared_take(void *handle, size_t index)
{
    XlRocksTransaction **items = handle;
    XlRocksTransaction *txn = items[index];
    items[index] = NULL;
    return txn;
}

void xl_rocksdb_prepared_dispose(void *handle, size_t count)
{
    XlRocksTransaction **items = handle;
    if (!items) return;
    for (size_t i = 0; i < count; ++i) xl_rocksdb_txn_close(items[i]);
    free(items);
}

int xl_rocksdb_txn_resolved(void *handle)
{
    return ((XlRocksTransaction *)handle)->resolved;
}

static int install_txn_snapshot(XlRocksTransaction *txn)
{
    if (!txn->snapshot_read) txn->snapshot_read = rocksdb_readoptions_create();
    if (!txn->snapshot_read) return 0;
    const rocksdb_snapshot_t *view = rocksdb_transaction_get_snapshot(txn->native);
    if (!view) return 0;
    /* Only the C wrapper is allocated. ReadOptions borrows the snapshot. */
    rocksdb_readoptions_set_snapshot(txn->snapshot_read, view);
    rocksdb_free((void *)view);
    return 1;
}

#ifdef XL_ROCKSDB_TRANSACTION_METRICS
#include "rocksdb_transaction_metrics.h"

int xl_rocksdb_txdb_locks(void *handle, size_t max_owners, size_t max_bytes,
                           XlRocksLockVisitor visitor, void *context)
{
    XlKvDatabase *db = handle;
    return xl_visit_txn_locks(db ? db->transaction_db : NULL, max_owners, max_bytes, visitor, context);
}

int xl_rocksdb_txn_undo_read(void *handle, void *column, const char *key, size_t length)
{
    XlRocksTransaction *txn = handle;
    XlRocksFamily *family = column;
    if (!txn || txn->prepared || txn->resolved ||
        (family && (!family->native || family->database != txn->db))) return 0;
    return xl_undo_txn_read(txn->native, family ? family->native : NULL, key, length);
}

int xl_rocksdb_txn_write_mode(void *handle, void *column, int mode, const char *key, size_t length,
                              const char *data, size_t size, int *code, int *subcode, void **detail)
{
    XlRocksTransaction *txn = handle;
    XlRocksFamily *family = column;
    if (!code || !subcode || !detail) return 0;
    *code = *subcode = 0;
    *detail = NULL;
    if (!txn || txn->prepared || txn->resolved ||
        (family && (!family->native || family->database != txn->db))) return 0;
    return xl_txn_write_mode(txn->native, family ? family->native : NULL, mode,
                             key, length, data, size, code, subcode, detail);
}

/* Own binary names and values across the individual xlang calls. No slices
 * into the database, the transaction, or the managed array escape a call. */
typedef struct XlWideRow {
    XlWideEntry *items;
    size_t count, capacity, bytes;
} XlWideRow;

void *xl_rocksdb_wide_create(void)
{
    return calloc(1, sizeof(XlWideRow));
}

void xl_rocksdb_wide_close(void *row)
{
    XlWideRow *fields = row;
    if (!fields) return;
    for (size_t i = 0; i < fields->count; ++i) free(fields->items[i].data);
    free(fields->items);
    free(fields);
}

int xl_rocksdb_wide_add(void *row, const char *name, size_t name_size, const char *value, size_t value_size)
{
    XlWideRow *fields = row;
    if (!fields || (!name && name_size) || (!value && value_size)) return 0;
    if (name_size > UINT32_MAX || value_size > UINT32_MAX || fields->count >= INT32_MAX ||
        name_size + value_size > UINT32_MAX - fields->bytes) return -2;
    if (fields->count == fields->capacity) {
        size_t capacity = fields->capacity ? fields->capacity * 2 : 4;
        XlWideEntry *items = malloc(capacity * sizeof(*items));
        if (!items) return 0;
        if (fields->count) memcpy(items, fields->items, fields->count * sizeof(*items));
        free(fields->items);
        fields->items = items;
        fields->capacity = capacity;
    }
    size_t bytes = name_size + value_size;
    char *copy = malloc(bytes ? bytes : 1);
    if (!copy) return 0;
    if (name_size) memcpy(copy, name, name_size);
    if (value_size) memcpy(copy + name_size, value, value_size);
    fields->items[fields->count++] = (XlWideEntry){copy, name_size, value_size};
    fields->bytes += bytes;
    return 1;
}

size_t xl_rocksdb_wide_count(void *row)
{
    return row ? ((XlWideRow *)row)->count : 0;
}

void xl_rocksdb_wide_part(void *row, size_t index, int value, xbytesview *out)
{
    XlWideRow *fields = row;
    if (!out) return;
    *out = (xbytesview){0};
    if (!fields || index >= fields->count) return;
    const XlWideEntry *item = &fields->items[index];
    const char *start = item->data + (value ? item->name_size : 0);
    size_t size = value ? item->value_size : item->name_size;
    *out = (xbytesview){(const unsigned char *)(size ? start : ""), size};
}

static int wide_fits_record(const XlWideRow *fields, size_t length)
{
    /* Up to two varint32 lengths per field, format tags, column count
     * and the enclosing record. The pinned SDKs both use 64-bit size_t. */
    return fields->bytes + 10 * fields->count + length + 32 <= UINT32_MAX;
}

int xl_rocksdb_put_entity(void *handle, void *column, void *row, rocksdb_writeoptions_t *options,
                          const char *key, size_t length, int *code, int *subcode, void **detail)
{
    XlKvDatabase *db = handle;
    XlRocksFamily *family = column;
    XlWideRow *fields = row;
    if (!code || !subcode || !detail) return 0;
    *code = *subcode = 0;
    *detail = NULL;
    /* Never write through a transaction database's unlocked base handle. */
    if (!db || db->transaction_db || db->optimistic_db || !fields || (!key && length) ||
        (family && (!family->native || family->database != db))) return 0;
    /* DBWithTTL adds a timestamp to plain values. A wide row cannot be
     * forwarded to its base database as an ordinary, timestamped Put. */
    if (db->with_ttl) return -3;
    if (length > UINT32_MAX || !wide_fits_record(fields, length)) return -2;
    return xl_db_put_entity(db->database, family ? family->native : NULL, options ? options : db->write_options,
                            key, length, fields->items, fields->count, code, subcode, detail);
}

int xl_rocksdb_get_entity(void *handle, void *column, void *row, void *view,
                          const char *key, size_t length, int *code, int *subcode, void **detail)
{
    XlKvDatabase *db = handle;
    XlRocksFamily *family = column;
    XlRocksSnapshot *snapshot = view;
    XlWideRow *fields = row;
    if (!code || !subcode || !detail) return 0;
    *code = *subcode = 0;
    *detail = NULL;
    if (!db || !fields || fields->count || (!key && length) || length > UINT32_MAX ||
        (snapshot && (!snapshot->native || snapshot->database != db)) ||
        (family && (!family->native || family->database != db))) return 0;
    if (db->with_ttl) return -3;
    return xl_db_read_entity(db->database, family ? family->native : NULL,
                             snapshot ? snapshot->options : db->read_options, key, length,
                             xl_rocksdb_wide_add, row, code, subcode, detail);
}

int xl_rocksdb_txn_entity(void *handle, void *column, void *row, int mode, int snapshot,
                          const char *key, size_t length, int *code, int *subcode, void **detail)
{
    XlRocksTransaction *txn = handle;
    XlRocksFamily *family = column;
    XlWideRow *fields = row;
    if (!code || !subcode || !detail) return 0;
    *code = *subcode = 0;
    *detail = NULL;
    if (!txn || txn->prepared || txn->resolved || !fields || (!key && length) || length > UINT32_MAX ||
        (family && (!family->native || family->database != txn->db))) return 0;
    rocksdb_column_family_handle_t *cf = family ? family->native : NULL;
    if (mode == 3 || mode == 4) {
        if (snapshot) return 0;
        if (!wide_fits_record(fields, length)) return -2;
        return xl_txn_put_entity(txn->native, txn->db->database, cf, key, length, fields->items, fields->count,
                                 mode == 4, code, subcode, detail);
    }
    if (mode < 0 || mode > 2 || fields->count) return 0;
    const rocksdb_readoptions_t *read = snapshot ? txn->snapshot_read : txn->db->read_options;
    return xl_txn_read_entity(txn->native, txn->db->database, cf, read, key, length, mode,
                              xl_rocksdb_wide_add, row, code, subcode, detail);
}

int xl_rocksdb_txn_pop_savepoint(void *handle)
{
    XlRocksTransaction *txn = handle;
    if (!txn || txn->prepared || txn->resolved) return 0;
    return xl_pop_txn_savepoint(txn->native);
}

int xl_rocksdb_txn_log_data(void *handle, const char *data, size_t length)
{
    XlRocksTransaction *txn = handle;
    if (!txn || txn->prepared || txn->resolved) return 0;
    return xl_put_txn_log_data(txn->native, data, length, txn->max_batch_size);
}

int xl_rocksdb_txn_deadlock_detect(void *handle)
{
    XlRocksTransaction *txn = handle;
    if (!txn || txn->prepared || txn->resolved) return -1;
    return xl_txn_deadlock_detect(txn->native);
}

int xl_rocksdb_txn_snapshot(void *handle, int action, uint64_t *sequence)
{
    XlRocksTransaction *txn = handle;
    if (!sequence) return -1;
    *sequence = 0;
    if (!txn || txn->prepared || txn->resolved || action < 0 || action > 3) return -1;
    if (action == 1 || action == 2) {
        retire_rocks_iterators(&txn->views);
        if (txn->snapshot_read) rocksdb_readoptions_set_snapshot(txn->snapshot_read, NULL);
    }
    /* Savepoint rollback and deferred updates may change the snapshot
     * without an explicit set call. Rebind before every snapshot read. */
    int result = xl_txn_snapshot(txn->native, action == 3 ? 0 : action, sequence);
    if (action == 3 && result == 1 && !install_txn_snapshot(txn)) return -1;
    return result;
}

void *xl_rocksdb_txn_hold_snapshot(void *handle)
{
    XlRocksTransaction *txn = handle;
    if (!txn || txn->prepared || txn->resolved) return NULL;
    return xl_txn_hold_snapshot(txn->native);
}

void xl_rocksdb_txn_drop_snapshot(void *hold)
{
    xl_txn_drop_snapshot(hold);
}

void *xl_rocksdb_txn_defer_snapshot(void *handle)
{
    XlRocksTransaction *txn = handle;
    if (!txn || txn->prepared || txn->resolved) return NULL;
    return xl_txn_defer_snapshot(txn->native);
}

int xl_rocksdb_txn_notice_read(void *notice, uint64_t *count, uint64_t *sequence)
{
    return xl_txn_notice_read(notice, count, sequence);
}

void xl_rocksdb_txn_notice_close(void *notice)
{
    xl_txn_notice_close(notice);
}

int xl_rocksdb_txn_timeout(void *handle, int64_t timeout_ms)
{
    XlRocksTransaction *txn = handle;
    return txn && !txn->prepared && !txn->resolved && xl_set_txn_timeout(txn->native, timeout_ms);
}

int xl_rocksdb_txn_metrics(void *handle, uint64_t *id, uint64_t *keys, uint64_t *puts,
                           uint64_t *entities, uint64_t *deletes, uint64_t *merges,
                           uint64_t *elapsed, int *state)
{
    XlRocksTransaction *txn = handle;
    XlTxnMetrics data = {0};
    int ok = txn && !txn->resolved && xl_read_txn_metrics(txn->native, &data);
    *id = data.id;
    *keys = data.keys;
    *puts = data.puts;
    *entities = data.entities;
    *deletes = data.deletes;
    *merges = data.merges;
    *elapsed = data.elapsed;
    *state = data.state;
    return ok;
}
#endif

int xl_rocksdb_txn_recovered(void *handle)
{
    return ((XlRocksTransaction *)handle)->recovered;
}

int xl_rocksdb_locked_store(void *database)
{
    return ((XlKvDatabase *)database)->transaction_db != NULL;
}

void *xl_rocksdb_txdb_open(const char *path, int optimistic, int create, int exclusive,
                          int sync, int create_columns, int64_t locks, size_t stripes,
                          int64_t transaction_timeout, int64_t write_timeout, const char *const *names, int count)
{
    return xl_rocksdb_txdb_open_configured(path, optimistic, create, exclusive, sync, create_columns,
                                          locks, stripes, transaction_timeout, write_timeout, 0, names, count);
}

void *xl_rocksdb_txdb_open_configured(const char *path, int optimistic, int create, int exclusive,
                                     int sync, int create_columns, int64_t locks, size_t stripes,
                                     int64_t transaction_timeout, int64_t write_timeout, int uint64_add,
                                     const char *const *names, int count)
{
    if (count < 0 || (size_t)count > (SIZE_MAX - sizeof(XlRocksOpen)) / sizeof(void *)) return NULL;
    XlRocksOpen *operation = calloc(1, sizeof(*operation) + (size_t)count * sizeof(operation->handles[0]));
    if (!operation) return NULL;
    operation->count = count;
    XlKvDatabase *db = operation->database = allocate_database();
    if (db) atomic_init(&db->prepared_lock, 0);
    rocksdb_options_t *options = rocksdb_options_create();
    rocksdb_transactiondb_options_t *txn = optimistic ? NULL : rocksdb_transactiondb_options_create();
    const rocksdb_options_t **columns = count ? malloc((size_t)count * sizeof(*columns)) : NULL;
    if (!db || !options || (!optimistic && !txn) || (count && !columns)) {
        xl_rocksdb_columns_dispose(operation);
        operation = NULL;
        goto done;
    }
    rocksdb_options_set_create_if_missing(options, create != 0);
    db->uint64_add = uint64_add;
    if (uint64_add) rocksdb_options_set_uint64add_merge_operator(options);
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
    if (db->transaction_db && !collect_recovered(db)) {
        xl_rocksdb_columns_dispose(operation);
        operation = NULL;
        goto done;
    }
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
        txn->max_batch_size = maximum;
        rocksdb_transaction_options_set_max_write_batch_size(settings, maximum);
        rocksdb_transaction_options_set_skip_prepare(settings, skip_prepare != 0);
        txn->native = rocksdb_transaction_begin(db->transaction_db, db->write_options, settings, NULL);
        rocksdb_transaction_options_destroy(settings);
    }
    if (!txn->native) goto failed;
    if (snapshot && !install_txn_snapshot(txn)) goto failed;
    retain_rocks_database(db);
    txn->db = db;
    txn->handles = 1;
    return txn;
failed:
    if (txn->snapshot_read) rocksdb_readoptions_destroy(txn->snapshot_read);
    if (txn->native) rocksdb_transaction_destroy(txn->native);
    free(txn);
    return NULL;
}

void xl_rocksdb_txn_close(void *handle)
{
    XlRocksTransaction *txn = handle;
    if (!txn) return;
    XlKvDatabase *db = txn->db;
    if (txn->prepared || txn->resolved) {
        lock_prepared(db);
        int keep = --txn->handles != 0 || (txn->recovered && txn->prepared);
        if (!keep && txn->prepared) unlink_prepared(txn);
        unlock_prepared(db);
        if (keep) {
            xl_rocksdb_close(db);
            return;
        }
    }
    retire_rocks_iterators(&txn->views);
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
    retire_rocks_iterators(&txn->views);
    rocksdb_transaction_prepare(txn->native, &error);
    if (!error) register_prepared(txn);
    return error;
}

void *xl_rocksdb_txn_commit(void *handle)
{
    XlRocksTransaction *txn = handle;
    char *error = NULL;
    retire_rocks_iterators(&txn->views);
    rocksdb_transaction_commit(txn->native, &error);
    if (!error) resolve_prepared(txn);
    return error;
}

void *xl_rocksdb_txn_rollback(void *handle)
{
    XlRocksTransaction *txn = handle;
    char *error = NULL;
    retire_rocks_iterators(&txn->views);
    rocksdb_transaction_rollback(txn->native, &error);
    if (!error) resolve_prepared(txn);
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
    retire_rocks_iterators(&txn->views);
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
    link_rocks_iterator(&txn->views, view);
    return view;
}

int xl_rocksdb_txn_iterator_live(void *handle)
{
    return ((XlRocksIterator *)handle)->native != NULL;
}

void *xl_rocksdb_flush_columns_create(int count)
{
    if (count <= 0 || (size_t)count > SIZE_MAX / sizeof(rocksdb_column_family_handle_t *)) return NULL;
    return malloc((size_t)count * sizeof(rocksdb_column_family_handle_t *));
}

void xl_rocksdb_flush_column_set(void *list, int index, void *handle)
{
    rocksdb_column_family_handle_t **columns = list;
    columns[index] = ((XlRocksFamily *)handle)->native;
}

void xl_rocksdb_flush_columns_close(void *list)
{
    free(list);
}

void *xl_rocksdb_flush_columns(void *database, int wait, void *list, int count)
{
    rocksdb_column_family_handle_t **columns = list;
    XlKvDatabase *db = database;
    rocksdb_flushoptions_t *options = rocksdb_flushoptions_create();
    if (!options) return &rocks_no_memory;
    rocksdb_flushoptions_set_wait(options, wait != 0);
    char *error = NULL;
    if (db->transaction_db)
        rocksdb_transactiondb_flush_cfs(db->transaction_db, options, columns, count, &error);
    else
        rocksdb_flush_cfs(db->database, options, columns, count, &error);
    rocksdb_flushoptions_destroy(options);
    return rocks_io_status(error);
}

void xl_rocksdb_txn_commit_timestamp(void *handle, uint64_t timestamp)
{
    rocksdb_transaction_set_commit_timestamp(((XlRocksTransaction *)handle)->native, timestamp);
}

void xl_rocksdb_txn_read_timestamp(void *handle, uint64_t timestamp)
{
    rocksdb_transaction_set_read_timestamp_for_validation(((XlRocksTransaction *)handle)->native, timestamp);
}

int xl_rocksdb_txn_rebuild(void *handle, void *source, void **error)
{
    XlRocksTransaction *txn = handle;
    XlRocksBatch *batch = source;
    *error = NULL;
    if (batch->database && batch->database != txn->db) return 0;
    char *err = NULL;
    retire_rocks_iterators(&txn->views);
    rocksdb_transaction_rebuild_from_writebatch(txn->native, batch->native, &err);
    *error = err;
    return 1;
}

void *xl_rocksdb_txn_index(void *handle)
{
    /* Only the wrapper is owned. Its index is part of the transaction. */
    return rocksdb_transaction_get_writebatch_wi(((XlRocksTransaction *)handle)->native);
}

void *xl_rocksdb_txn_rebuild_index(void *handle, void *source)
{
    XlRocksTransaction *txn = handle;
    char *error = NULL;
    retire_rocks_iterators(&txn->views);
    rocksdb_transaction_rebuild_from_writebatch_wi(txn->native, source, &error);
    return error;
}

int xl_rocksdb_index_count(void *handle)
{
    return rocksdb_writebatch_wi_count(handle);
}

void xl_rocksdb_index_data(void *handle, xbytesview *out)
{
    size_t length;
    const char *data = rocksdb_writebatch_wi_data(handle, &length);
    *out = (xbytesview){(const unsigned char *)(length ? data : ""), length};
}

void *xl_rocksdb_index_get(void *handle, void *column, void *database, int with_db, const char *key, size_t length)
{
    XlRocksFamily *family = column;
    XlKvDatabase *db = database;
    XlKvResult *result = calloc(1, sizeof(*result));
    if (!result) return NULL;
    if (!key) key = "";
    if (with_db) {
        result->data = family
            ? rocksdb_writebatch_wi_get_from_batch_and_db_cf(handle, db->database, db->read_options,
                family->native, key, length, &result->length, &result->error)
            : rocksdb_writebatch_wi_get_from_batch_and_db(handle, db->database, db->read_options,
                key, length, &result->length, &result->error);
    } else {
        rocksdb_options_t *options = rocksdb_options_create();
        if (!options) {
            free(result);
            return NULL;
        }
        if (db && db->uint64_add) rocksdb_options_set_uint64add_merge_operator(options);
        result->data = family
            ? rocksdb_writebatch_wi_get_from_batch_cf(handle, options, family->native,
                key, length, &result->length, &result->error)
            : rocksdb_writebatch_wi_get_from_batch(handle, options, key, length, &result->length, &result->error);
        rocksdb_options_destroy(options);
    }
    return result;
}

void *xl_rocksdb_merge(void *handle, void *column, const char *key, size_t key_length,
                       const char *operand, size_t size)
{
    XlKvDatabase *db = handle;
    XlRocksFamily *family = column;
    char *error = NULL;
    if (!key) key = "";
    if (!operand) operand = "";
    if (db->transaction_db) {
        if (family) rocksdb_transactiondb_merge_cf(db->transaction_db, db->write_options,
            family->native, key, key_length, operand, size, &error);
        else rocksdb_transactiondb_merge(db->transaction_db, db->write_options,
            key, key_length, operand, size, &error);
    } else {
        if (family) rocksdb_merge_cf(db->database, db->write_options, family->native,
            key, key_length, operand, size, &error);
        else rocksdb_merge(db->database, db->write_options, key, key_length, operand, size, &error);
    }
    return error;
}

void *xl_rocksdb_txn_merge(void *handle, void *column, const char *key, size_t key_length,
                           const char *operand, size_t size)
{
    XlRocksTransaction *txn = handle;
    XlRocksFamily *family = column;
    char *error = NULL;
    if (!key) key = "";
    if (!operand) operand = "";
    if (family) rocksdb_transaction_merge_cf(txn->native, family->native, key, key_length, operand, size, &error);
    else rocksdb_transaction_merge(txn->native, key, key_length, operand, size, &error);
    return error;
}

int xl_rocksdb_batch_merge(void *handle, void *column, const char *key, size_t key_length,
                           const char *operand, size_t size)
{
    XlRocksBatch *batch = handle;
    XlRocksFamily *family = column;
    if (!key) key = "";
    if (!operand) operand = "";
    if (!batch_accepts(batch, family)) return 0;
    int before = rocksdb_writebatch_count(batch->native);
    if (family) {
        rocksdb_writebatch_merge_cf(batch->native, family->native, key, key_length, operand, size);
    } else rocksdb_writebatch_merge(batch->native, key, key_length, operand, size);
    return batch_appended(batch, family, before, BATCH_COLUMN);
}
