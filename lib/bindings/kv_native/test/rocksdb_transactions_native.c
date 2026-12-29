#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fail_at;
static int fail_recovered;
static size_t recovered_size;

static void *test_malloc(size_t size)
{
    if (fail_at && --fail_at == 0) return NULL;
    return malloc(size);
}

static void *test_calloc(size_t count, size_t size)
{
    if (fail_at && --fail_at == 0) return NULL;
    if (fail_recovered && count == 1 && size == recovered_size && --fail_recovered == 0) return NULL;
    return calloc(count, size);
}

#define XL_KV_ROCKSDB
#define malloc test_malloc
#define calloc test_calloc
#include "../native/kv_binding.c"
#undef malloc
#undef calloc

static void *open_columns(const char *path, int optimistic)
{
    const char *names[] = {"default", "notes"};
    return xl_rocksdb_txdb_open(path, optimistic, 1, 0, 0, 1, -1, 8, 0, 0, names, 2);
}

#ifdef XL_ROCKSDB_TRANSACTION_METRICS
static void test_database_rows(const char *path)
{
    const char *names[] = {"default", "notes"};
    void *op = xl_rocksdb_columns_open(path, 0, 0, 0, 0, 0, names, 2);
    assert(op);
    XlKvDatabase *db = xl_rocksdb_columns_database(op);
    XlRocksFamily *notes = xl_rocksdb_columns_take(op, 1);
    assert(db && notes);
    xl_rocksdb_columns_dispose(op);
    int code = 1, subcode = 2;
    void *detail = db;
    void *row = xl_rocksdb_wide_create();
    assert(row && xl_rocksdb_wide_add(row, NULL, 0, "A\0B", 3) == 1);
    for (int n = 0; n < 4; ++n)
        assert(xl_rocksdb_wide_add(row, "abcd" + n, 1, NULL, 0) == 1);
    assert(!xl_rocksdb_put_entity(db, notes, row, NULL, NULL, 1, &code, &subcode, &detail));
    assert(!code && !subcode && !detail);
    assert(xl_rocksdb_put_entity(db, notes, row, NULL, "w", SIZE_MAX, &code, &subcode, &detail) == -2);
    assert(xl_rocksdb_put_entity(db, notes, row, NULL, "w", 1, &code, &subcode, &detail) == 1);
    assert(!code && !subcode && !detail);
    assert(!xl_rocksdb_get_entity(db, notes, row, NULL, "w", 1, &code, &subcode, &detail));
    xl_rocksdb_wide_close(row);
    void *view = xl_rocksdb_snapshot_create(db);
    assert(view);
    row = xl_rocksdb_wide_create();
    assert(row && xl_rocksdb_wide_add(row, NULL, 0, "new", 3) == 1);
    assert(xl_rocksdb_put_entity(db, notes, row, db->write_options, "w", 1, &code, &subcode, &detail) == 1);
    assert(!code && !subcode && !detail);
    xl_rocksdb_wide_close(row);
    for (int i = 1; i <= 8; ++i) {
        row = xl_rocksdb_wide_create();
        assert(row);
        fail_at = i <= 7 ? i : 0;
        int result = xl_rocksdb_get_entity(db, notes, row, view, "w", 1, &code, &subcode, &detail);
        assert(!fail_at && !code && !subcode && !detail);
        if (i <= 7) {
            assert(result == 0);
        } else {
            xbytesview part;
            assert(result == 1 && xl_rocksdb_wide_count(row) == 5);
            xl_rocksdb_wide_part(row, 0, 1, &part);
            assert(part.Size == 3 && !memcmp(part.Data, "A\0B", 3));
        }
        xl_rocksdb_wide_close(row);
    }
    xl_rocksdb_snapshot_close(view);
    xl_rocksdb_family_close(notes);
    xl_rocksdb_close(db);
}

static void test_wide_rows(XlKvDatabase *db, XlRocksFamily *family)
{
    int code, subcode;
    void *detail;
    xbytesview part = {NULL, 99};
    fail_at = 1;
    assert(!xl_rocksdb_wide_create() && !fail_at);
    xl_rocksdb_wide_close(NULL);
    void *row = xl_rocksdb_wide_create();
    assert(row && !xl_rocksdb_wide_count(row));
    xl_rocksdb_wide_part(row, 0, 0, &part);
    assert(!part.Data && !part.Size);
    assert(!xl_rocksdb_wide_add(row, NULL, 1, NULL, 0));
    assert(xl_rocksdb_wide_add(row, "k", 1, "v", UINT32_MAX) == -2);
    for (int i = 1; i <= 2; ++i) {
        fail_at = i;
        assert(!xl_rocksdb_wide_add(row, NULL, 0, NULL, 0) && !fail_at);
        assert(!xl_rocksdb_wide_count(row));
    }
    char key[] = "a\0b", value[] = "1\0x";
    assert(xl_rocksdb_wide_add(row, key, 3, value, 3) == 1);
    *key = *value = 'z';
    xl_rocksdb_wide_part(row, 0, 0, &part);
    assert(part.Size == 3 && !memcmp(part.Data, "a\0b", 3));
    xl_rocksdb_wide_part(row, 0, 1, &part);
    assert(part.Size == 3 && !memcmp(part.Data, "1\0x", 3));
    for (int i = 0; i < 3; ++i)
        assert(xl_rocksdb_wide_add(row, "xyz" + i, 1, NULL, 0) == 1);
    fail_at = 1;
    assert(!xl_rocksdb_wide_add(row, NULL, 0, "s", 1) && !fail_at && xl_rocksdb_wide_count(row) == 4);
    assert(xl_rocksdb_wide_add(row, NULL, 0, "s", 1) == 1);
    void *tx = xl_rocksdb_txn_begin(db, 0, 0, 0, -1, 50, 0, 1);
    assert(tx);
    assert(!xl_rocksdb_put_entity(db, family, row, NULL, "w", 1, &code, &subcode, &detail));
    assert(!code && !subcode && !detail);
    assert(!xl_rocksdb_txn_entity(tx, family, row, 3, 0, NULL, 1, &code, &subcode, &detail));
    assert(!code && !subcode && !detail);
    assert(xl_rocksdb_txn_entity(tx, family, row, 3, 0, "w", 1, &code, &subcode, &detail) == 1);
    assert(!code && !subcode && !detail);
    assert(xl_rocksdb_wide_add(row, "a\0b", 3, "copy", 4) == 1);
    assert(xl_rocksdb_txn_entity(tx, family, row, 4, 0, "w", 1, &code, &subcode, &detail) == -1);
    xl_rocksdb_wide_close(row);
    for (int i = 1; i <= 8; ++i) {
        row = xl_rocksdb_wide_create();
        assert(row);
        fail_at = i <= 7 ? i : 0;
        int rc = xl_rocksdb_txn_entity(tx, family, row, 0, 0, "w", 1, &code, &subcode, &detail);
        assert(!fail_at && !code && !subcode && !detail);
        if (i <= 7) {
            assert(!rc);
        } else {
            assert(rc == 1 && xl_rocksdb_wide_count(row) == 5);
            xl_rocksdb_wide_part(row, 1, 1, &part);
            assert(part.Size == 3 && !memcmp(part.Data, "1\0x", 3));
        }
        xl_rocksdb_wide_close(row);
    }
    assert(!xl_rocksdb_txn_rollback(tx));
    xl_rocksdb_txn_close(tx);
}

static void test_snapshot_controls(XlKvDatabase *db)
{
    uint64_t seq = 12, count = 0, earlier = 0;
    assert(xl_rocksdb_txn_snapshot(NULL, 0, &seq) == -1 && !seq);
    assert(!xl_rocksdb_txn_hold_snapshot(NULL));
    assert(!xl_rocksdb_txn_defer_snapshot(NULL));
    assert(!xl_rocksdb_txn_notice_read(NULL, &count, &seq));
    xl_rocksdb_txn_notice_close(NULL);
    xl_rocksdb_txn_drop_snapshot(NULL);
    for (int repeat = 0; repeat < 32; ++repeat) {
        void *tx = xl_rocksdb_txn_begin(db, 0, 0, 0, -1, 50, 0, 1);
        assert(tx && xl_rocksdb_txn_snapshot(tx, 0, &seq) == 0);
        assert(!xl_rocksdb_txn_hold_snapshot(tx));
        assert(xl_rocksdb_txn_snapshot(tx, -1, &seq) == -1);
        assert(xl_rocksdb_txn_snapshot(tx, 4, &seq) == -1);
        assert(xl_rocksdb_txn_snapshot(tx, 1, NULL) == -1);
        assert(xl_rocksdb_txn_snapshot(tx, 1, &earlier) == 1);
        void *held = xl_rocksdb_txn_hold_snapshot(tx);
        assert(held);
        assert(xl_rocksdb_txn_snapshot(tx, 2, &seq) == 0);
        xl_rocksdb_txn_drop_snapshot(held);
        void *notice = xl_rocksdb_txn_defer_snapshot(tx);
        assert(notice && !xl_rocksdb_txn_notice_read(notice, NULL, &seq));
        assert(!xl_rocksdb_txn_notice_read(notice, &count, NULL));
        assert(xl_rocksdb_txn_notice_read(notice, &count, &seq) && !count && !seq);
        xl_rocksdb_txn_savepoint(tx);
        if (repeat & 1) {
            xl_rocksdb_txn_notice_close(notice);
            notice = NULL;
        }
        for (int n = 1; n <= 2; n++) {
            assert(!xl_rocksdb_txn_put(tx, NULL, "snapshot", 8, "local", 5));
            assert(xl_rocksdb_txn_snapshot(tx, 3, &seq) == 1 && seq >= earlier);
            if (notice) {
                assert(xl_rocksdb_txn_notice_read(notice, &count, &seq));
                assert(count == (uint64_t)n && seq >= earlier);
            }
            if (n == 1) {
                assert(!xl_rocksdb_txn_rollback_savepoint(tx));
                assert(xl_rocksdb_txn_snapshot(tx, 0, &seq) == 0);
            }
        }
        assert(!xl_rocksdb_txn_rollback(tx));
        xl_rocksdb_txn_close(tx);
        if (notice) {
            assert(xl_rocksdb_txn_notice_read(notice, &count, &seq) && count == 2);
            xl_rocksdb_txn_notice_close(notice);
        }
    }
}

static int visit_lock(void *context, const char *key, size_t size, uint32_t family,
                      int exclusive, uint64_t owner)
{
    assert(owner != 0 && family != 0 && exclusive && size == 1 && key[0] == 'x');
    ++*(int *)context;
    return 79;
}
#endif

static void exercise(const char *path, int optimistic)
{
    for (int allocation = 1; allocation <= 3; ++allocation) {
        fail_at = allocation;
        assert(!open_columns(path, optimistic) && fail_at == 0);
    }
    void *op = open_columns(path, optimistic);
    assert(op);
    XlKvDatabase *db = xl_rocksdb_columns_database(op);
    assert(db);
    fail_at = 1;
    assert(!xl_rocksdb_columns_take(op, 1));
    XlRocksFamily *notes = xl_rocksdb_columns_take(op, 1);
    assert(notes);
    xl_rocksdb_columns_dispose(op);
    assert(atomic_load(&db->references) == 2);
    void *duplicate = NULL, *failure = NULL;
    xl_rocksdb_family_create(db, "notes", &duplicate, &failure);
    assert(!duplicate && failure);
    rocksdb_free(failure);
    fail_at = 1;
    assert(!xl_rocksdb_flush_columns_create(1));
    void *flush = xl_rocksdb_flush_columns_create(1);
    assert(flush);
    xl_rocksdb_flush_column_set(flush, 0, notes);
    assert(!xl_rocksdb_flush_columns(db, 1, flush, 1));
    xl_rocksdb_flush_columns_close(flush);
    fail_at = 1;
    assert(!xl_rocksdb_txn_begin(db, 1, 0, 0, -1, 50, 0, 1));
    assert(atomic_load(&db->references) == 2);
    assert(!xl_rocksdb_txdb_put(db, "x", 1, "prev", 4));
#ifdef XL_ROCKSDB_TRANSACTION_METRICS
    test_wide_rows(db, notes);
    test_snapshot_controls(db);
    assert(atomic_load(&db->references) == 2);
#endif
    void *txn = xl_rocksdb_txn_begin(db, 1, 0, 0, -1, 50, 0, 1);
    assert(txn && atomic_load(&db->references) == 3);
#ifdef XL_ROCKSDB_TRANSACTION_METRICS
    int code = 77, subcode = 88;
    void *detail = txn;
    assert(!xl_rocksdb_txn_write_mode(NULL, notes, 2, NULL, 0, NULL, 0, &code, &subcode, &detail));
    assert(!detail && !code && !subcode);
    assert(!xl_rocksdb_txn_write_mode(txn, notes, 2, NULL, 1, NULL, 0, &code, &subcode, &detail));
    assert(!xl_rocksdb_txn_write_mode(txn, notes, 2, "X", 1, NULL, 1, &code, &subcode, &detail));
    assert(!xl_rocksdb_txn_write_mode(txn, NULL, 2, "X", (size_t)UINT32_MAX + 1, NULL, 0, &code, &subcode, &detail));
    assert(!xl_rocksdb_txn_write_mode(txn, NULL, 0, NULL, 0, NULL, 0, &code, &subcode, &detail));
    assert(!xl_rocksdb_txn_write_mode(txn, NULL, 2, NULL, 0, NULL, 0, NULL, &subcode, &detail));
    xl_rocksdb_txn_savepoint(txn);
    assert(xl_rocksdb_txn_write_mode(txn, notes, 2, "x\0y", 3, "a\0b", 3, &code, &subcode, &detail));
    assert(!detail && !code && !subcode);
    assert(xl_rocksdb_txn_write_mode(txn, notes, 5, "x\0y", 3, NULL, 0, &code, &subcode, &detail));
    assert(!detail && !code && !subcode);
    assert(!xl_rocksdb_txn_rollback_savepoint(txn));
    assert(!xl_rocksdb_txn_log_data(NULL, NULL, 0));
    assert(xl_rocksdb_txn_deadlock_detect(NULL) == -1);
    assert(xl_rocksdb_txn_deadlock_detect(txn) == 0);
    assert(!xl_rocksdb_txn_log_data(txn, NULL, 1));
    assert(xl_rocksdb_txn_log_data(txn, "x", (size_t)UINT32_MAX + 1) == -2);
    assert(xl_rocksdb_txn_pop_savepoint(txn) == -1);
    xl_rocksdb_txn_savepoint(txn);
    assert(xl_rocksdb_txn_log_data(txn, NULL, 0) == 1);
    assert(xl_rocksdb_txn_log_data(txn, "a\0b", 3) == 1);
    assert(xl_rocksdb_txn_pop_savepoint(txn) == 1);
    assert(xl_rocksdb_txn_pop_savepoint(txn) == -1);
#endif
    assert(!xl_rocksdb_txn_put(txn, notes, "x", 1, "a\0b", 3));
#ifdef XL_ROCKSDB_TRANSACTION_METRICS
    int visited = 0;
    assert(xl_rocksdb_txdb_locks(NULL, 1, 1, visit_lock, &visited) == -1);
    assert(xl_rocksdb_txdb_locks(db, 1, 1, NULL, &visited) == -1);
    if (optimistic) {
        assert(xl_rocksdb_txdb_locks(db, 1, 1, visit_lock, &visited) == -1 && visited == 0);
    } else {
        assert(xl_rocksdb_txdb_locks(db, 0, 1, visit_lock, &visited) == -2);
        assert(xl_rocksdb_txdb_locks(db, 1, 0, visit_lock, &visited) == -2 && visited == 0);
        assert(xl_rocksdb_txdb_locks(db, 1, 1, visit_lock, &visited) == 79 && visited == 1);
        assert(xl_rocksdb_txdb_locks(db, SIZE_MAX, SIZE_MAX, visit_lock, &visited) == 79 && visited == 2);
    }
#endif
    void *index = xl_rocksdb_txn_index(txn);
    assert(index && xl_rocksdb_index_count(index) == 1);
    fail_at = 1;
    assert(!xl_rocksdb_index_get(index, notes, db, 0, "x", 1));
    XlKvResult *indexed = xl_rocksdb_index_get(index, notes, db, 0, "x", 1);
    assert(indexed && indexed->length == 3 && !memcmp(indexed->data, "a\0b", 3));
    xl_rocksdb_dispose(indexed);
    xl_rocksdb_free_text(index);
    fail_at = 1;
    assert(!xl_rocksdb_txn_get(txn, notes, 0, "x", 1));
    fail_at = 1;
    assert(!xl_rocksdb_txn_iterator(txn, notes, 1));
    assert(atomic_load(&notes->references) == 1);

    void *pin = NULL, *error = NULL;
    fail_at = 1;
    xl_rocksdb_get_pinned(db, NULL, "x", 1, &pin, &error);
    assert(!pin && error == &rocks_no_memory && !fail_at);
    xl_rocksdb_status_dispose(error);
    fail_at = 1;
    xl_rocksdb_txn_get_pinned(txn, notes, 0, 0, 0, "x", 1, &pin, &error);
    assert(!pin && error == &rocks_no_memory && !fail_at);
    assert(atomic_load(&db->references) == 3);
    xl_rocksdb_status_dispose(error);
    xl_rocksdb_txn_get_pinned(txn, notes, 0, 1, 1, "x", 1, &pin, &error);
    assert(pin && !error && atomic_load(&db->references) == 4);

    assert(!xl_rocksdb_multi_create(SIZE_MAX, 1));
    fail_at = 1;
    assert(!xl_rocksdb_multi_create(3, 1));
    void *batch = xl_rocksdb_multi_create(3, 1);
    XlRocksKey keys[] = {{"x", 1}, {"x", 1}, {NULL, 0}};
    assert(batch && !xl_rocksdb_multi_get(batch, db, txn, 1, 0, keys, 2));
    assert(!xl_rocksdb_multi_get(batch, db, txn, 1, 0, keys, 3));
    for (size_t i = 0; i < 3; ++i) xl_rocksdb_multi_family(batch, i, notes);
    assert(xl_rocksdb_multi_get(batch, db, txn, 1, 0, keys, 3));
    void *data = NULL;
    size_t length = 0;
    xl_rocksdb_multi_take(batch, 0, &data, &length);
    assert(data && length == 3 && !memcmp(data, "a\0b", 3));
    xl_rocksdb_multi_close(batch);
    rocksdb_free(data);

    void *a = xl_rocksdb_txn_iterator(txn, notes, 1);
    void *b = xl_rocksdb_txn_iterator(txn, NULL, 0);
    void *c = xl_rocksdb_txn_iterator(txn, notes, 0);
    assert(a && b && c && atomic_load(&notes->references) == 3);
    xl_rocksdb_iterator_close(b);
    xl_rocksdb_family_close(notes);
    xl_rocksdb_close(db);
    if (!optimistic) {
        assert(!xl_rocksdb_txn_set_name(txn, "pending", 7));
        assert(!xl_rocksdb_txn_prepare(txn));
#ifdef XL_ROCKSDB_TRANSACTION_METRICS
        uint64_t sequence;
        assert(xl_rocksdb_txn_snapshot(txn, 1, &sequence) == -1);
        assert(!xl_rocksdb_txn_defer_snapshot(txn));
        assert(!xl_rocksdb_txn_hold_snapshot(txn));
        assert(!xl_rocksdb_txn_log_data(txn, NULL, 0));
        assert(!xl_rocksdb_txn_pop_savepoint(txn));
        assert(xl_rocksdb_txn_deadlock_detect(txn) == -1);
#endif
    }
    xl_rocksdb_txn_close(txn);
    assert(!xl_rocksdb_txn_iterator_live(a) && !xl_rocksdb_txn_iterator_live(c));
    xl_rocksdb_iterator_close(a);
    xl_rocksdb_iterator_close(c);
    assert(atomic_load(&db->references) == 1);
    xbytesview view;
    xl_rocksdb_pin_value(pin, &view);
    assert(xl_rocksdb_pin_size(pin) == 3 && !memcmp(view.Data, "a\0b", 3));
    xl_rocksdb_pin_close(pin);

    op = open_columns(path, optimistic);
    assert(op);
    notes = xl_rocksdb_columns_take(op, 1);
    assert(notes);
    xl_rocksdb_get_pinned(notes->database, notes, "x", 1, &pin, &error);
    assert(!pin && !error);
    xl_rocksdb_family_close(notes);
    xl_rocksdb_columns_dispose(op);
}

/* Write two decisions left open by a previous process. The xlang crash
 * fixture separately exercises abrupt process termination in JIT and AOT. */
static void check_recovery_allocations(const char *path)
{
    void *op = open_columns(path, 0);
    assert(op);
    XlKvDatabase *db = xl_rocksdb_columns_database(op);
    xl_rocksdb_columns_dispose(op);
    assert(db);
    for (char key = 'a'; key <= 'b'; ++key) {
        XlRocksTransaction *txn = xl_rocksdb_txn_begin(db, 0, 0, 0, -1, 50, 0, 0);
        assert(txn && !xl_rocksdb_txn_set_name(txn, &key, 1));
        assert(!xl_rocksdb_txn_put(txn, NULL, &key, 1, "pending", 7));
        char *error = NULL;
        rocksdb_transaction_prepare(txn->native, &error);
        assert(!error);
        xl_rocksdb_txn_close(txn);
    }
    assert(!xl_rocksdb_flush_wal(db, 1));
    xl_rocksdb_close(db);

    for (int index = 1; index <= 2; ++index) {
        fail_recovered = index;
        assert(!open_columns(path, 0) && fail_recovered == 0);
    }
    op = open_columns(path, 0);
    assert(op);
    db = xl_rocksdb_columns_database(op);
    xl_rocksdb_columns_dispose(op);
    assert(db);
    void *items = NULL;
    size_t count = 0;
    fail_at = 1;
    xl_rocksdb_txdb_prepared(db, &items, &count);
    assert(!items && count == 2 && atomic_load(&db->references) == 1);
    xl_rocksdb_txdb_prepared(db, &items, &count);
    assert(items && count == 2 && atomic_load(&db->references) == 3);
    void *alias = xl_rocksdb_prepared_take(items, 1);
    xl_rocksdb_prepared_dispose(items, count);
    assert(atomic_load(&db->references) == 2);
    xl_rocksdb_txdb_prepared(db, &items, &count);
    assert(items && count == 2 && atomic_load(&db->references) == 4);
    void *one = xl_rocksdb_prepared_take(items, 0);
    void *two = xl_rocksdb_prepared_take(items, 1);
    assert(alias == two && xl_rocksdb_txn_recovered(two));
    xl_rocksdb_prepared_dispose(items, count);
    xl_rocksdb_close(db);
    assert(!xl_rocksdb_txn_commit(one));
    assert(!xl_rocksdb_txn_rollback(two));
    assert(xl_rocksdb_txn_resolved(alias));
#ifdef XL_ROCKSDB_TRANSACTION_METRICS
    uint64_t sequence;
    assert(xl_rocksdb_txn_snapshot(alias, 2, &sequence) == -1);
    assert(!xl_rocksdb_txn_defer_snapshot(alias));
    assert(!xl_rocksdb_txn_log_data(alias, "x", 1));
    assert(!xl_rocksdb_txn_pop_savepoint(alias));
    assert(xl_rocksdb_txn_deadlock_detect(alias) == -1);
#endif
    xl_rocksdb_txn_close(one);
    xl_rocksdb_txn_close(two);
    xl_rocksdb_txn_close(alias);
}

int main(void)
{
    const char *path = getenv("XLANG_KV_PATH");
    const char *copy = getenv("XLANG_KV_COPY");
    assert(path && copy);
    exercise(path, 0);
    exercise(copy, 1);
#ifdef XL_ROCKSDB_TRANSACTION_METRICS
    test_database_rows(copy);
#endif
    recovered_size = sizeof(XlRocksTransaction);
    check_recovery_allocations(path);
    puts("RocksDB transaction allocation and release ok");
    return 0;
}
