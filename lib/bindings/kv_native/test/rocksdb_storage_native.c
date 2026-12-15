#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fail_at;

static void *storage_malloc(size_t size)
{
    if (fail_at && --fail_at == 0) return NULL;
    return malloc(size);
}

#define XL_KV_ROCKSDB
#define malloc storage_malloc
#include "../native/kv_binding.c"
#undef malloc

static void test_paths(void)
{
    const char *names[] = {"one", "two"};
    const uint64_t sizes[] = {1024, UINT64_C(4294967305)};
    rocksdb_options_t *opts = rocksdb_options_create();
    assert(!storage_paths(names, sizes, SIZE_MAX));
    fail_at = 1;
    assert(!xl_rocksdb_db_paths(opts, names, sizes, 2) && !fail_at);
    fail_at = 1;
    assert(!xl_rocksdb_cf_paths(opts, names, sizes, 2) && !fail_at);
#ifdef _WIN32
    if (file_code_page() != CP_UTF8) {
        /* Release the first native DbPath if conversion of the second fails. */
        for (int i = 2; i <= 5; ++i) {
            fail_at = i;
            assert(!xl_rocksdb_db_paths(opts, names, sizes, 2) && !fail_at);
        }
    }
#endif
    assert(xl_rocksdb_cf_paths(opts, names, sizes, 2));
    assert(xl_rocksdb_db_paths(opts, names, sizes, 2));
    assert(xl_rocksdb_cf_paths(opts, NULL, NULL, 0));
    assert(xl_rocksdb_db_paths(opts, NULL, NULL, 0));
    rocksdb_options_destroy(opts);
}

static void test_allocator(void)
{
    rocksdb_memory_allocator_t *allocator = NULL;
    void *error = NULL;
    xl_rocksdb_allocator_create(&allocator, &error);
    if (error) {
        assert(!allocator && strstr(error, "Not implemented"));
        rocksdb_free(error);
        puts("jemalloc nodump unsupported");
    } else {
        assert(allocator);
        rocksdb_memory_allocator_destroy(allocator);
        puts("jemalloc nodump available");
    }
}

static void test_cache(void)
{
    rocksdb_options_t *opts = rocksdb_options_create();
    rocksdb_block_based_table_options_t *table = rocksdb_block_based_options_create();
    rocksdb_cache_t *cache = rocksdb_cache_create_lru(4194304);
    rocksdb_write_buffer_manager_t *manager = rocksdb_write_buffer_manager_create_with_cache(1048576, cache, false);
    rocksdb_block_based_options_set_filter_policy(table, rocksdb_filterpolicy_create_bloom(12));
    rocksdb_block_based_options_set_block_cache(table, cache);
    rocksdb_options_set_write_buffer_manager(opts, manager);
    rocksdb_options_set_block_based_table_factory(opts, table);
    rocksdb_block_based_options_set_filter_policy(table, rocksdb_filterpolicy_create_ribbon(10));
    rocksdb_options_set_row_cache(opts, cache);
    rocksdb_options_set_blob_cache(opts, cache);
    rocksdb_cache_destroy(cache);
    rocksdb_block_based_options_destroy(table);
    rocksdb_write_buffer_manager_destroy(manager);
    rocksdb_options_t *copy = rocksdb_options_create_copy(opts);
    rocksdb_options_destroy(opts);

    XlRocksEnvironment *env = xl_rocksdb_environment_create(1);
    assert(env);
    rocksdb_options_set_env(copy, env->env);
    rocksdb_options_set_create_if_missing(copy, 1);
    XlKvDatabase *db = xl_rocksdb_with_options("/storage", copy, 0, 0, 0, 0, 0);
    assert(xl_rocksdb_valid(db));
    xl_rocksdb_storage_adopt_env(db, env);
    assert(atomic_load(&env->references) == 2);
    xl_rocksdb_environment_close(env);
    rocksdb_options_destroy(copy);
    assert(!xl_rocksdb_put(db, "k", 1, "data", 4));

    void *data, *error;
    XlRocksRange range = {NULL, 0, "z", 1};
    fail_at = 1;
    xl_rocksdb_range_sizes(db, NULL, 1, &range, 1, &data, &error);
    assert(!fail_at && !data && !error);
    xl_rocksdb_range_sizes(db, NULL, 1, &range, 1, &data, &error);
    assert(!error && data && xl_rocksdb_range_size(data, 0) > 0);
    xl_rocksdb_range_close(data);
    rocksdb_memory_consumers_t *list = rocksdb_memory_consumers_create();
    xl_rocksdb_consumers_db(list, db);
    rocksdb_memory_usage_t *usage = NULL;
    xl_rocksdb_consumers_usage(list, &usage, &error);
    assert(!error && usage);
    rocksdb_memory_consumers_destroy(list);
    XlRocksFamily *cf = xl_rocksdb_family_default(db);
    assert(cf);
    xl_rocksdb_close(db);
    assert(atomic_load(&env->references) == 1);
    assert(!xl_rocksdb_family_put(cf, "z", 1, "data", 4));
    xl_rocksdb_family_close(cf);
    assert(rocksdb_approximate_memory_usage_get_mem_table_total(usage) > 0);
    rocksdb_approximate_memory_usage_destroy(usage);
}

int main(void)
{
    test_paths();
    test_allocator();
    test_cache();
    puts("RocksDB storage transfer, lifetime and allocation failures ok");
    return 0;
}
