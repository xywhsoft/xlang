#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <unistd.h>
#endif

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

#ifndef _WIN32
#include <pthread.h>
#endif

static void read_one(XlKvDatabase *db)
{
    char *error = NULL;
    size_t length = 0;
    char *value = rocksdb_get(db->database, db->read_options, "x", 1, &length, &error);
    assert(!error && value && length == 1 && value[0] == 'y');
    rocksdb_free(value);
}

#ifdef _WIN32
static DWORD WINAPI thread_counters(void *arg)
#else
static void *thread_counters(void *arg)
#endif
{
    assert(!xl_rocksdb_perf_active() && xl_rocksdb_perf_level(0) == rocksdb_disable);
    assert(xl_rocksdb_perf_begin(rocksdb_enable_count));
    rocksdb_perfcontext_t *context = rocksdb_perfcontext_create();
    assert(context);
    rocksdb_perfcontext_reset(context);
    read_one(arg);
    read_one(arg);
    assert(rocksdb_perfcontext_metric(context, rocksdb_get_read_bytes) == 2);
    char *report = xl_rocksdb_perf_report(context, 1);
    assert(report && strstr(report, "get_read_bytes = 2"));
    rocksdb_free(report);
    rocksdb_perfcontext_reset(context);
    rocksdb_perfcontext_destroy(context);
    xl_rocksdb_perf_end();
    assert(xl_rocksdb_perf_level(0) == rocksdb_disable);
    return 0;
}

static void check_performance(XlKvDatabase *db)
{
    assert(xl_rocksdb_perf_level(rocksdb_enable_time) == rocksdb_enable_time);
    assert(xl_rocksdb_perf_begin(rocksdb_enable_count));
    assert(!xl_rocksdb_perf_begin(rocksdb_enable_time));
    rocksdb_perfcontext_t *context = rocksdb_perfcontext_create();
    assert(context);
    rocksdb_perfcontext_reset(context);
    read_one(db);
    assert(rocksdb_perfcontext_metric(context, rocksdb_get_read_bytes) == 1);
#ifdef _WIN32
    HANDLE thread = CreateThread(NULL, 0, thread_counters, db, 0, NULL);
    assert(thread && WaitForSingleObject(thread, INFINITE) == WAIT_OBJECT_0);
    CloseHandle(thread);
#else
    pthread_t thread;
    assert(!pthread_create(&thread, NULL, thread_counters, db));
    assert(!pthread_join(thread, NULL));
#endif
    assert(xl_rocksdb_perf_active() && xl_rocksdb_perf_level(0) == rocksdb_enable_count);
    assert(rocksdb_perfcontext_metric(context, rocksdb_get_read_bytes) == 1);
    rocksdb_perfcontext_destroy(context);
    xl_rocksdb_perf_end();
    assert(xl_rocksdb_perf_level(0) == rocksdb_enable_time);
    assert(xl_rocksdb_perf_level(rocksdb_disable) == rocksdb_disable);
    puts("RocksDB independent thread measurements ok");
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
    check_performance(db);
    void *cursor, *failure;
    size_t references = atomic_load(&db->references);
    fail_at = 1;
    xl_rocksdb_wal_open(db, 0, &cursor, &failure);
    assert(!cursor && failure == &rocks_no_memory && !fail_at);
    xl_rocksdb_status_dispose(failure);
    assert(atomic_load(&db->references) == references);
    xl_rocksdb_wal_open(db, 0, &cursor, &failure);
    assert(cursor && !failure && atomic_load(&db->references) == references + 1);
    assert(!xl_rocksdb_hold_files(db) && atomic_load(&db->references) == references + 2);
    void *raw;
    uint64_t sequence;
    int count;
    xl_rocksdb_wal_read(cursor, &raw, &sequence, &count, &failure);
    assert(!failure && raw && count == 1);
    xl_rocksdb_wal_close(cursor);
    assert(!xl_rocksdb_release_files(db) && atomic_load(&db->references) == references);
    xbytesview bytes;
    xl_rocksdb_wal_data(raw, &bytes);
    assert(bytes.Size > 12);
    xl_rocksdb_wal_release(raw);
    assert(!xl_rocksdb_batch_rollback(batch));
    assert(!batch->database && !batch->marks);
    xl_rocksdb_batch_close(batch);
}

static void secondary_and_ttl(const char *path)
{
    rocksdb_options_t *options = rocksdb_options_create();
    assert(options);
    rocksdb_options_set_create_if_missing(options, 1);
    const char *names[] = {"default"};
    char folder[1024];
    int len = snprintf(folder, sizeof(folder), "%s-ttl", path);
    assert(len > 0 && (size_t)len < sizeof(folder));
    /* Fail before calling the vendor. Check partially built descriptors. */
    for (int i = 1; i <= 3; ++i) {
        fail_at = i;
        assert(!xl_rocksdb_secondary_columns(path, folder, options, NULL, names, 1) && !fail_at);
    }
    XlKvDatabase *db = xl_rocksdb_with_options(folder, options, 0, 0, 0, 1, 0);
    assert(db && xl_rocksdb_valid(db) && xl_rocksdb_uses_ttl(db));
    void *family, *failure;
    fail_at = 1;
    xl_rocksdb_family_create_ttl(db, "temporary", options, 1, &family, &failure);
    assert(!family && !failure && !fail_at);
    xl_rocksdb_family_create_ttl(db, "temporary", options, 1, &family, &failure);
    assert(family && !failure);
    XlRocksFamily *temporary = family;
    xl_rocksdb_family_create_ttl(db, "temporary", options, 1, &family, &failure);
    assert(!family && failure);
    rocksdb_free(failure);
    assert(!xl_rocksdb_family_put(temporary, "a", 1, "v", 1));
    rocksdb_flushoptions_t *flush = rocksdb_flushoptions_create();
    rocksdb_flushoptions_set_wait(flush, 1);
    assert(rocksdb_flushoptions_get_wait(flush));
    char *error = NULL;
    rocksdb_flush_cf(db->database, flush, temporary->native, &error);
    assert(!error);
#ifdef _WIN32
    Sleep(3000);
#else
    sleep(3);
#endif
    /* TTL enforces expiry on compaction, not the read path. */
    size_t size = 0;
    char *value = rocksdb_get_cf(db->database, db->read_options, temporary->native, "a", 1, &size, &error);
    assert(!error && value && size == 1 && *value == 'v');
    rocksdb_free(value);
    assert(!xl_rocksdb_family_put(temporary, "b", 1, "v", 1));
    rocksdb_flush_cf(db->database, flush, temporary->native, &error);
    assert(!error);
    rocksdb_compact_range_cf(db->database, temporary->native, NULL, 0, NULL, 0);
    value = rocksdb_get_cf(db->database, db->read_options, temporary->native, "a", 1, &size, &error);
    assert(!error && !value);
    rocksdb_flushoptions_destroy(flush);
    xl_rocksdb_family_close(temporary);
    xl_rocksdb_close(db);
    rocksdb_options_destroy(options);
    puts("RocksDB secondary allocation and TTL compaction ok");
}

int main(void)
{
    allocation_failures();
    roundtrip();
    ownership(getenv("XLANG_KV_PATH"));
    secondary_and_ttl(getenv("XLANG_KV_PATH"));
    puts("RocksDB batch allocation, validation and retained ownership ok");
    return 0;
}
