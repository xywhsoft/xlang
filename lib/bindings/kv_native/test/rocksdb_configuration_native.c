#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fail_at;

static void *config_malloc(size_t size)
{
    if (fail_at && --fail_at == 0) return NULL;
    return malloc(size);
}

static void *config_calloc(size_t count, size_t size)
{
    if (fail_at && --fail_at == 0) return NULL;
    return calloc(count, size);
}

#define XL_KV_ROCKSDB
#define malloc config_malloc
#define calloc config_calloc
#include "../native/kv_binding.c"
#undef malloc
#undef calloc

static void test_delimited_prefix(void)
{
    char separator[] = {'\0', (char)0xff};
    const char key[] = {'x', 0, 0, (char)0xff, 'y'};
    assert(!xl_rocksdb_delimited_new("", 0));
    assert(!xl_rocksdb_delimited_new("x", SIZE_MAX));
    fail_at = 1;
    assert(!xl_rocksdb_delimited_new("/", 1) && !fail_at);
    XlDelimitedPrefix *p = xl_rocksdb_delimited_new(separator, sizeof(separator));
    assert(p);
    separator[1] = 'x';
    assert(!strcmp(delimited_name(p), "xlang.DelimitedPrefix.v1.00ff"));
    assert(!delimited_domain(p, NULL, 0) && !delimited_domain(p, key, 3));
    assert(delimited_domain(p, key, sizeof(key)));
    size_t length = 0;
    assert(delimited_transform(p, key, sizeof(key), &length) == key && length == 4);
#ifndef _WIN32
    assert(delimited_range(p, key, 4) && !delimited_range(p, key, 5) && !delimited_range(p, NULL, 0));
#endif
    xl_rocksdb_delimited_destroy(p);
    xl_rocksdb_delimited_destroy(NULL);
    rocksdb_options_t *options = rocksdb_options_create();
    p = xl_rocksdb_delimited_new("::", 2);
    assert(p && xl_rocksdb_delimited_length(p, "bin::aa", 7) == 5);
    xl_rocksdb_delimited_take(options, p);
    rocksdb_options_t *copied = rocksdb_options_create_copy(options);
    assert(xl_rocksdb_option_prefix(options, 1, 0));
    rocksdb_options_destroy(options);
    assert(xl_rocksdb_delimited_length(p, "::key", 5) == 2);
    rocksdb_options_destroy(copied);
}

int main(void)
{
    test_delimited_prefix();
    const char *path = getenv("XLANG_KV_PATH");
    const char *names[] = {"default", "data"};
    assert(path);
    rocksdb_options_t *opts = rocksdb_options_create();
    rocksdb_options_set_create_if_missing(opts, 1);
    rocksdb_options_set_create_missing_column_families(opts, 1);
    assert(xl_rocksdb_option_prefix(opts, 0, 1));
    assert(!xl_rocksdb_descriptors_create(-1));
    fail_at = 1;
    assert(!xl_rocksdb_descriptors_create(2) && !fail_at);
    XlRocksDescriptors *list = xl_rocksdb_descriptors_create(2);
    assert(list);
    xl_rocksdb_descriptors_set(list, 0, opts);
    assert(!xl_rocksdb_descriptors_open(path, opts, list, 0, 0, 0, names, 1));
    assert(!xl_rocksdb_descriptors_open(path, opts, list, 0, 0, 0, names, 2));
    const char cutoff[8] = {1};
    assert(!xl_rocksdb_trim_columns(path, opts, NULL, 0, names, 2, NULL, 8));
    assert(!xl_rocksdb_trim_columns(path, opts, NULL, 0, names, 2, cutoff, 7));
    assert(!xl_rocksdb_trim_columns(path, opts, list, 0, names, 2, cutoff, 8));
    for (int i = 1; i <= 3; ++i) {
        fail_at = i;
        assert(!xl_rocksdb_trim_columns(path, opts, NULL, 0, names, 2, cutoff, 8) && !fail_at);
    }
    xl_rocksdb_descriptors_set(list, 1, opts);
    for (int i = 1; i <= 3; ++i) {
        fail_at = i;
        assert(!xl_rocksdb_descriptors_open(path, opts, NULL, 0, 0, 0, names, 2) && !fail_at);
    }
    fail_at = 1;
    assert(!xl_rocksdb_with_options(path, opts, 0, 0, 0, 0, 0) && !fail_at);
    fail_at = 1;
    assert(!xl_rocksdb_with_options(path, opts, 0, 1, 0, 0, 0) && !fail_at);
#ifdef _WIN32
    if (file_code_page() != CP_UTF8) {
        fail_at = 1;
        assert(!xl_rocksdb_log_dir(opts, path) && !fail_at);
        fail_at = 2;
        assert(!xl_rocksdb_wal_dir(opts, path) && !fail_at);
    }
#endif
    XlRocksOpen *opened = xl_rocksdb_descriptors_open(path, opts, list, 0, 0, 0, names, 2);
    xl_rocksdb_descriptors_close(list);
    assert(opened);
    XlKvDatabase *db = xl_rocksdb_columns_database(opened);
    assert(db && db->column_options);
    void *out, *error;
    fail_at = 1;
    xl_rocksdb_family_create_with(db, "abandoned", opts, &out, &error);
    assert(!fail_at && !out && !error);
    rocksdb_options_destroy(opts);
    XlRocksFamily *cf = xl_rocksdb_columns_take(opened, 1);
    xl_rocksdb_columns_dispose(opened);
    assert(cf && !xl_rocksdb_family_put(cf, "key", 3, "value", 5));
    fail_at = 1;
    assert(!xl_rocksdb_buffer_new(8) && !fail_at);
    assert(!xl_rocksdb_buffer_new(SIZE_MAX));
    XlRocksBuffer *buffer = xl_rocksdb_buffer_new(4);
    assert(buffer);
    memset(buffer->data, 'X', 4);
    assert(!xl_rocksdb_get_into(db, NULL, cf, buffer, "key", 3));
    assert(xl_rocksdb_buffer_state(buffer) == 1 && xl_rocksdb_buffer_size(buffer) == 5);
    assert(!memcmp(buffer->data, "XXXX", 4));
    xbytesview bytes;
    xl_rocksdb_buffer_value(buffer, &bytes);
    assert(!bytes.Size);
    assert(!xl_rocksdb_get_into(db, NULL, cf, buffer, "missing", 7));
    assert(!xl_rocksdb_buffer_state(buffer) && !xl_rocksdb_buffer_size(buffer));
    xl_rocksdb_buffer_close(buffer);
    buffer = xl_rocksdb_buffer_new(5);
    assert(buffer && !xl_rocksdb_get_into(db, NULL, cf, buffer, "key", 3));
    xl_rocksdb_buffer_value(buffer, &bytes);
    assert(xl_rocksdb_buffer_state(buffer) == 2 && bytes.Size == 5 && !memcmp(bytes.Data, "value", 5));
    fail_at = 1;
    xl_rocksdb_get_pinned(db, cf, "key", 3, &out, &error);
    assert(!fail_at && !out && error == &rocks_no_memory);
    xl_rocksdb_status_dispose(error);
    xl_rocksdb_get_pinned(db, cf, "key", 3, &out, &error);
    assert(out && !error && xl_rocksdb_pin_size(out) == 5);
    xl_rocksdb_pin_close(out);
    rocksdb_wait_for_compact_options_t *wait = rocksdb_wait_for_compact_options_create();
    rocksdb_wait_for_compact_options_set_close_db(wait, 1);
    rocksdb_wait_for_compact_options_set_timeout(wait, 10000000);
    assert(!xl_rocksdb_cancel_background(NULL, 1));
    assert(!xl_rocksdb_cancel_background(db, 0));
    assert(!xl_rocksdb_cancel_background(db, 1));
    assert(xl_rocksdb_wait_compact(db, wait, &error) == -1 && !error);
    xl_rocksdb_family_close(cf);
    assert(xl_rocksdb_wait_compact(db, wait, &error) == 1 && !error);
    rocksdb_wait_for_compact_options_destroy(wait);
    xl_rocksdb_close(db);
    xl_rocksdb_buffer_value(buffer, &bytes);
    assert(bytes.Size == 5 && !memcmp(bytes.Data, "value", 5));
    xl_rocksdb_buffer_close(buffer);
    rocksdb_env_t *env = rocksdb_create_default_env();
    rocksdb_cache_t *cache = rocksdb_cache_create_lru(1024 * 1024);
    fail_at = 1;
    xl_rocksdb_latest_options(path, env, cache, 0, &out, &error);
    assert(!fail_at && !out && error == &rocks_no_memory);
    xl_rocksdb_status_dispose(error);
    xl_rocksdb_latest_options(path, env, cache, 0, &out, &error);
    assert(!error && out && xl_rocksdb_latest_count(out) == 2);
    assert(!strcmp(xl_rocksdb_latest_name(out, 0), names[0]));
    assert(!strcmp(xl_rocksdb_latest_name(out, 1), names[1]));
    assert(!xl_rocksdb_latest_name(out, 2) && !xl_rocksdb_latest_family(out, 2));
    rocksdb_options_t *copy = rocksdb_options_create_copy(xl_rocksdb_latest_database(out));
    rocksdb_options_t *family = rocksdb_options_create_copy(xl_rocksdb_latest_family(out, 1));
    rocksdb_cache_destroy(cache);
    rocksdb_env_destroy(env);
    xl_rocksdb_latest_destroy(out);
    assert(rocksdb_options_get_create_if_missing(copy));
    assert(rocksdb_options_get_write_buffer_size(family) > 0);
    rocksdb_options_destroy(family);
    rocksdb_options_destroy(copy);
    puts("RocksDB read buffers, pin cleanup, descriptors, saved options and close ordering ok");
    return 0;
}
