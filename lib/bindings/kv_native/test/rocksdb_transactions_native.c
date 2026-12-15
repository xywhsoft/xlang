#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fail_at;

static void *test_malloc(size_t size)
{
    if (fail_at && --fail_at == 0) return NULL;
    return malloc(size);
}

static void *test_calloc(size_t count, size_t size)
{
    if (fail_at && --fail_at == 0) return NULL;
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
    fail_at = 1;
    assert(!xl_rocksdb_txn_begin(db, 1, 0, 0, -1, 50, 0, 1));
    assert(atomic_load(&db->references) == 2);
    assert(!xl_rocksdb_txdb_put(db, "x", 1, "prev", 4));
    void *txn = xl_rocksdb_txn_begin(db, 1, 0, 0, -1, 50, 0, 1);
    assert(txn && atomic_load(&db->references) == 3);
    assert(!xl_rocksdb_txn_put(txn, notes, "x", 1, "a\0b", 3));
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

int main(void)
{
    const char *path = getenv("XLANG_KV_PATH");
    const char *copy = getenv("XLANG_KV_COPY");
    assert(path && copy);
    exercise(path, 0);
    exercise(copy, 1);
    puts("RocksDB transaction allocation and release ok");
    return 0;
}
