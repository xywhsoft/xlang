#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fail_at;

static void *batch_malloc(size_t size)
{
    if (fail_at && --fail_at == 0) return NULL;
    return malloc(size);
}

static void *batch_calloc(size_t count, size_t size)
{
    if (fail_at && --fail_at == 0) return NULL;
    return calloc(count, size);
}

#define XL_KV_ROCKSDB
#define malloc batch_malloc
#define calloc batch_calloc
#include "../native/kv_binding.c"
#undef malloc
#undef calloc

static void allocation_failures(void)
{
    fail_at = 1;
    assert(!xl_rocksdb_batch_configured(0, 0, 8, 0) && !fail_at);
    assert(!xl_rocksdb_batch_configured(0, 0, 3, 0));
    XlRocksBatch *batch = xl_rocksdb_batch_create();
    assert(batch);
    XlRocksKey key[] = {{"k", 1}, {NULL, 0}};
    XlRocksKey value[] = {{"v", 1}, {"2", 1}};
    for (int i = 1; i <= 2; ++i) {
        fail_at = i;
        assert(xl_rocksdb_batch_putv(batch, NULL, key, 2, value, 2) == -2 && !fail_at);
        fail_at = i;
        assert(xl_rocksdb_batch_mergev(batch, NULL, key, 2, value, 2) == -2 && !fail_at);
        fail_at = i;
        assert(xl_rocksdb_batch_delete_rangev(batch, NULL, key, 2, value, 2) == -2 && !fail_at);
    }
    fail_at = 1;
    assert(xl_rocksdb_batch_deletev(batch, NULL, key, 2) == -2 && !fail_at);
    assert(xl_rocksdb_batch_delete_rangev(batch, NULL, key, 2, value, 1) == -1);
    assert(xl_rocksdb_batch_count(batch) == 0 && !xl_rocksdb_batch_has_ranges(batch));
    assert(xl_rocksdb_batch_savepoint(batch));
    assert(xl_rocksdb_batch_putv(batch, NULL, key, 2, value, 2) == 1);
    fail_at = 1;
    assert(!xl_rocksdb_batch_savepoint(batch) && !fail_at);
    assert(!xl_rocksdb_batch_rollback(batch));
    assert(xl_rocksdb_batch_count(batch) == 0);
    assert(xl_rocksdb_batch_savepoint(batch));
    assert(xl_rocksdb_batch_savepoint(batch));
    xl_rocksdb_batch_clear(batch);
    assert(!batch->marks);
    assert(xl_rocksdb_batch_savepoint(batch));
    xl_rocksdb_batch_close(batch);
}

static void roundtrip(void)
{
    XlRocksBatch *batch = xl_rocksdb_batch_create();
    assert(batch);
    assert(xl_rocksdb_batch_put(batch, NULL, "abc", 3, "v", 1) == 1);
    assert(xl_rocksdb_batch_log(batch, "log", 3) == 1);
    assert(xl_rocksdb_batch_single(batch, NULL, "x", 1) == 1);
    assert(xl_rocksdb_batch_remove_range(batch, NULL, "a", 1, "z", 1) == 1);
    size_t n;
    const char *raw = rocksdb_writebatch_data(batch->native, &n);
    void *copy = NULL;
    for (size_t i = 0; i < n; ++i) {
        assert(!xl_rocksdb_batch_restore(raw, i, NULL, 0, &copy) && !copy);
    }
    fail_at = 1;
    assert(xl_rocksdb_batch_restore(raw, n, NULL, 0, &copy) == -2 && !copy && !fail_at);
    assert(xl_rocksdb_batch_restore(raw, n, NULL, 0, &copy) == 1 && copy);
    assert(xl_rocksdb_batch_has_ranges(copy) && xl_rocksdb_batch_count(copy) == 3);
    int widths[] = {1, 0, 1, 1};
    void *err;
    assert(xl_rocksdb_batch_timestamps(copy, widths, 3, "q", 1, &err) == 0 && !err);
    assert(xl_rocksdb_batch_timestamps(copy, widths, 4, "qq", 2, &err) == 0 && !err);
    size_t m;
    const char *after = rocksdb_writebatch_data(((XlRocksBatch *)copy)->native, &m);
    assert(n == m && !memcmp(raw, after, n));
    xl_rocksdb_batch_close(batch);
    assert(xl_rocksdb_batch_timestamps(copy, widths, 4, "q", 1, &err) == 1 && !err);
    xl_rocksdb_batch_close(copy);
}

static void ownership(const char *path)
{
    XlKvDatabase *db = xl_rocksdb_open(path, 1, 1, 0);
    assert(xl_rocksdb_valid(db));
    XlRocksFamily *cf = xl_rocksdb_family_default(db);
    assert(cf);
    XlRocksBatch *batch = xl_rocksdb_batch_create();
    assert(xl_rocksdb_batch_savepoint(batch));
    assert(xl_rocksdb_batch_put(batch, cf, "x", 1, "y", 1) == 1);
    assert(xl_rocksdb_batch_savepoint(batch));
    assert(xl_rocksdb_batch_remove_range(batch, cf, "a", 1, "z", 1) == 1);
    xl_rocksdb_family_close(cf);
    xl_rocksdb_close(db);
    assert(!xl_rocksdb_batch_rollback(batch));
    assert(batch->database == db && !xl_rocksdb_batch_has_ranges(batch));
    void *err;
    assert(xl_rocksdb_batch_write(db, batch, &err) && !err);
    assert(!xl_rocksdb_batch_rollback(batch));
    assert(!batch->database && !batch->marks);
    xl_rocksdb_batch_close(batch);
}

int main(void)
{
    allocation_failures();
    roundtrip();
    ownership(getenv("XLANG_KV_PATH"));
    puts("RocksDB batch allocation, validation and retained ownership ok");
    return 0;
}
