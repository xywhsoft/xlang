#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fail_at;

static void *sst_malloc(size_t size)
{
    if (fail_at && --fail_at == 0) return NULL;
    return malloc(size);
}

static void *sst_calloc(size_t count, size_t size)
{
    if (fail_at && --fail_at == 0) return NULL;
    return calloc(count, size);
}

#define XL_KV_ROCKSDB
#define malloc sst_malloc
#define calloc sst_calloc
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

static void writer_test(const char *file)
{
    XlRocksIndexOwner owner = {.Hold = hold, .Drop = drop};
    int context = 0;
    assert(!xl_rocksdb_sst_custom("test", compare, &context, &owner));
    context = 1;
    fail_at = 1;
    assert(!xl_rocksdb_sst_custom("test", compare, &context, &owner));
    assert(!holds && !drops && !fail_at);
    fail_at = 1;
    assert(!xl_rocksdb_sst_create());
    XlRocksSst *writer = xl_rocksdb_sst_custom("test", compare, &context, &owner);
    assert(writer && holds == 1);
    fail_at = 1;
#ifdef _WIN32
    if (file_code_page() != CP_UTF8) {
        /* The two code page conversion allocations precede the status owner. */
        for (int i = 1; i <= 2; ++i) {
            fail_at = i;
            void *failure = xl_rocksdb_sst_configure(writer, "unrecognized_sst_option=1");
            assert(!fail_at && failure && strstr(xl_rocksdb_status_message(failure), "decode"));
            xl_rocksdb_status_dispose(failure);
        }
        fail_at = 3;
    }
#endif
    assert(xl_rocksdb_sst_configure(writer, "unrecognized_sst_option=1") == &rocks_no_memory);
    assert(!fail_at);
    xl_rocksdb_sst_close(writer);
    assert(drops == 1);
    writer = xl_rocksdb_sst_custom("test", compare, &context, &owner);
    assert(writer && holds == 2);
    assert(!xl_rocksdb_sst_configure(writer, ""));
    assert(!xl_rocksdb_sst_open(writer, file));
    assert(!xl_rocksdb_sst_put(writer, NULL, 0, NULL, 0));
    assert(!xl_rocksdb_sst_put(writer, "k", 1, "value", 5));
    assert(comparisons && drops == 1);
    /* Deliberately abandon a partial file. */
    xl_rocksdb_sst_close(writer);
    assert(drops == holds);
}

static void version_test(const char *path, const char *file)
{
    const char ts[] = {1,0,0,0,0,0,0,0};
    const char *settings = "comparator=leveldb.BytewiseComparator.u64ts";
    const char *names[] = {"default"};
    for (int i = 1; i <= 3; ++i) {
        fail_at = i;
        assert(!xl_rocksdb_columns_open_options(path, 1, 0, 0, 0, 0, 0, settings, NULL, names, 1));
        assert(!fail_at);
    }
    XlRocksOpen *open = xl_rocksdb_columns_open_options(path, 1, 0, 0, 0, 0, 0, settings, NULL, names, 1);
    assert(open);
    XlKvDatabase *db = xl_rocksdb_columns_database(open);
    assert(db);
    xl_rocksdb_columns_dispose(open);
    XlRocksSst *writer = xl_rocksdb_sst_create();
    assert(writer && !xl_rocksdb_sst_configure(writer, settings));
    assert(!xl_rocksdb_sst_open(writer, file));
    assert(!xl_rocksdb_sst_put_with_ts(writer, "a", 1, ts, sizeof(ts), "b\0c", 3));
    assert(!xl_rocksdb_sst_finish(writer));
    xl_rocksdb_sst_close(writer);
    const char *files[] = {file};
#ifdef _WIN32
    if (file_code_page() != CP_UTF8) {
        const char *pair[] = {file, file};
        for (int i = 1; i <= 5; ++i) {
            fail_at = i;
            void *failure = xl_rocksdb_ingest(db, NULL, pair, 2, 1, 1, 1, 1, 0, 0);
            assert(!fail_at && failure && *xl_rocksdb_status_message(failure));
            xl_rocksdb_status_dispose(failure);
        }
    }
#endif
    assert(!xl_rocksdb_ingest(db, NULL, files, 1, 1, 1, 1, 1, 0, 0));
    FILE *left = fopen(file, "rb");
    assert(!left);
    fail_at = 1;
    assert(!xl_rocksdb_get_at(db, NULL, NULL, "a", 1, ts, sizeof(ts)));
    assert(!fail_at);
    assert(!xl_rocksdb_multi_create_at(SIZE_MAX, 1));
    fail_at = 1;
    assert(!xl_rocksdb_multi_create_at(3, 1));
    XlRocksVersion *one = xl_rocksdb_get_at(db, NULL, NULL, "a", 1, ts, sizeof(ts));
    assert(one && xl_rocksdb_found(one) && xl_rocksdb_length(one) == 3);
    XlRocksKey keys[] = {{"a", 1}, {"b", 1}, {"a", 1}};
    XlRocksMulti *multi = xl_rocksdb_multi_create_at(3, 0);
    assert(multi);
    assert(!xl_rocksdb_multi_get_at(multi, db, NULL, keys, 1, ts, sizeof(ts)));
    assert(xl_rocksdb_multi_get_at(multi, db, NULL, keys, 3, ts, sizeof(ts)) == 1);
    void *meta = xl_rocksdb_column_metadata(db, NULL);
    assert(meta && !xl_rocksdb_level_metadata(meta, SIZE_MAX));
    xl_rocksdb_close(db);
    uint64_t size;
    size_t count, levels;
    xl_rocksdb_column_metadata_info(meta, &size, &count, &levels);
    assert(size && count == 1 && levels);
    for (size_t i = 0; i < levels; ++i) {
        void *level = xl_rocksdb_level_metadata(meta, i);
        assert(level && !xl_rocksdb_sst_metadata(level, SIZE_MAX));
        xl_rocksdb_level_metadata_close(level);
    }
    xl_rocksdb_column_metadata_close(meta);
    char *value = xl_rocksdb_take(one);
    xl_rocksdb_version_close(one);
    void *stamp;
    size_t width;
    xl_rocksdb_multi_take_timestamp(multi, 0, &stamp, &width);
    assert(width == sizeof(ts) && !multi->values[1] && multi->values[2]);
    xl_rocksdb_multi_close(multi);
    assert(!memcmp(value, "b\0c", 3) && !memcmp(stamp, ts, width));
    rocksdb_free(value);
    rocksdb_free(stamp);
}

int main(void)
{
    const char *path = getenv("XLANG_KV_PATH");
    const char *file = getenv("XLANG_KV_COPY");
    assert(path && file);
    writer_test(file);
    version_test(path, file);
#ifdef _WIN32
    for (int i = 1; i <= 2; ++i) {
        fail_at = i;
        assert(!xl_rocksdb_manager_create(NULL) && !fail_at);
    }
#endif
    puts("RocksDB SST abandonment, allocation and version ownership ok");
    return 0;
}
