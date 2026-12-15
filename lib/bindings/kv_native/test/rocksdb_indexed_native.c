#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fail_at;

static void *indexed_malloc(size_t size)
{
    if (fail_at && --fail_at == 0) return NULL;
    return malloc(size);
}

static void *indexed_calloc(size_t count, size_t size)
{
    if (fail_at && --fail_at == 0) return NULL;
    return calloc(count, size);
}

#define XL_KV_ROCKSDB
#define malloc indexed_malloc
#define calloc indexed_calloc
#include "../native/kv_binding.c"
#undef malloc
#undef calloc

static int holds, drops, comparisons;
static bool hold(const void *state)
{
    if (!*(const int *)state) return false;
    ++holds;
    return true;
}

static bool drop(const void *state)
{
    assert(*(const int *)state);
    ++drops;
    return true;
}

static int compare(const char *a, size_t n, const char *b, size_t m, void *state)
{
    ++comparisons;
    int order = index_compare(state, a, n, b, m);
    return (order > 0) - (order < 0);
}

static void owner_test(const char *path)
{
    XlRocksIndexOwner owner = {.Hold = hold, .Drop = drop};
    int context = 0;
    assert(!xl_rocksdb_indexed_custom(0, 1, 0, 0, compare, &context, &owner));
    assert(!holds && !drops);
    context = 1;
    fail_at = 1;
    assert(!xl_rocksdb_indexed_custom(0, 1, 0, 0, compare, &context, &owner));
    assert(!holds && !drops && !fail_at);
    XlRocksIndexed *batch = xl_rocksdb_indexed_custom(0, 1, 0, 0, compare, &context, &owner);
    assert(batch && holds == 1);
    assert(xl_rocksdb_indexed_put(batch, NULL, "key", 3, "new", 3) == 1);
    assert(xl_rocksdb_indexed_put(batch, NULL, "other", 5, "other", 5) == 1);
    assert(comparisons > 0);
    XlKvDatabase *db = xl_rocksdb_open(path, 1, 1, 0);
    assert(db && xl_rocksdb_valid(db));
    assert(!xl_rocksdb_put(db, "key", 3, "old", 3));
    fail_at = 1;
    assert(!xl_rocksdb_indexed_iterator(batch, db, NULL, NULL));
    assert(!fail_at && batch->references == 1 && atomic_load(&db->references) == 1);
    fail_at = 1;
    assert(!xl_rocksdb_indexed_get(batch, db, NULL, NULL, "key", 3));
    assert(!fail_at && atomic_load(&db->references) == 1);
#ifdef XL_ROCKSDB_COLUMN_EXPORT
    void *pin = NULL, *error = NULL;
    fail_at = 1;
    xl_rocksdb_indexed_pin(batch, db, NULL, NULL, "key", 3, &pin, &error);
    assert(!pin && error == &rocks_no_memory && !fail_at);
    xl_rocksdb_status_dispose(error);
    assert(atomic_load(&db->references) == 1);
#endif
    XlRocksIterator *first = xl_rocksdb_indexed_iterator(batch, db, NULL, NULL);
    XlRocksIterator *last = xl_rocksdb_indexed_iterator(batch, db, NULL, NULL);
    assert(first && last && batch->references == 3);
    assert(xl_rocksdb_indexed_put(batch, NULL, "key", 3, "end", 3) == 1);
    assert(!first->native && !last->native && !batch->views && batch->references == 1);
    xl_rocksdb_iterator_close(last);
    xl_rocksdb_iterator_close(first);
    first = xl_rocksdb_indexed_iterator(batch, db, NULL, NULL);
    assert(first && batch->references == 2);
    xl_rocksdb_indexed_close(batch);
    xl_rocksdb_close(db);
    assert(drops == 0);
    xl_rocksdb_iterator_first(first);
    assert(xl_rocksdb_iterator_valid(first));
    xbytesview value;
    xl_rocksdb_iterator_value(first, 0, &value);
    assert(value.Size == 3 && !memcmp(value.Data, "end", 3));
    xl_rocksdb_iterator_close(first);
    assert(holds == 1 && drops == 1);
}

static void records_test(void)
{
    fail_at = 1;
    assert(!xl_rocksdb_indexed_create(0, 1, 0, 0));
    assert(!xl_rocksdb_indexed_create(0, 1, 0, 1));
    fail_at = 1;
    assert(!xl_rocksdb_indexed_columns(1));
    XlRocksIndexed *batch = xl_rocksdb_indexed_create(0, 1, 0, 8);
    assert(batch);
    XlRocksKey key[] = {{"a", 1}, {NULL, 0}, {"b", 1}};
    XlRocksKey data[] = {{"v\0", 2}};
    for (int attempt = 1; attempt <= 2; ++attempt) {
        fail_at = attempt;
        assert(xl_rocksdb_indexed_putv(batch, NULL, key, 3, data, 1) == -1);
        assert(!fail_at && !xl_rocksdb_index_count(batch->native));
    }
    assert(xl_rocksdb_indexed_putv(batch, NULL, key, 3, data, 1) == 1);
    int bad[] = {3};
    assert(xl_rocksdb_indexed_update_timestamps(batch, bad, 1, "xyz", 3) == &indexed_invalid_width);
    assert(xl_rocksdb_indexed_update_timestamps(batch, bad, 0, "x", 1) == &indexed_invalid_width);
    int good[] = {1};
    assert(!xl_rocksdb_indexed_update_timestamps(batch, good, 1, "z", 1));
    XlKvResult *item = xl_rocksdb_indexed_get(batch, NULL, NULL, NULL, "az", 2);
    assert(item && item->length == 2 && !memcmp(item->data, "v\0", 2));
    xl_rocksdb_dispose(item);
    assert(xl_rocksdb_indexed_log(batch, NULL, 0) == 1);
    assert(xl_rocksdb_indexed_delete(batch, NULL, "xx", 2) == 1);
    size_t length;
    const char *raw = rocksdb_writebatch_wi_data(batch->native, &length);
    for (size_t size = 0; size <= length; ++size) {
        XlRocksIndexed *copy = xl_rocksdb_indexed_create(0, 1, 0, 0);
        assert(copy);
        assert(xl_rocksdb_indexed_restore(copy, raw, size, NULL, 0) == (size == length));
        xl_rocksdb_indexed_close(copy);
    }
    xl_rocksdb_indexed_close(batch);
}

int main(void)
{
    const char *path = getenv("XLANG_KV_PATH");
    assert(path);
    owner_test(path);
    records_test();
    puts("RocksDB indexed ownership, allocation and decoding ok");
    return 0;
}
