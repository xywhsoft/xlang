#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fail_allocate;

static void *test_malloc(size_t size)
{
    if (fail_allocate) {
        fail_allocate = 0;
        return NULL;
    }
    return malloc(size);
}

static void *test_calloc(size_t count, size_t size)
{
    if (fail_allocate) {
        fail_allocate = 0;
        return NULL;
    }
    return calloc(count, size);
}

#define XL_KV_ROCKSDB
#define malloc test_malloc
#define calloc test_calloc
#include "../native/kv_binding.c"
#undef malloc
#undef calloc

int main(void)
{
    const char *path = getenv("XLANG_KV_PATH");
    const char *copy = getenv("XLANG_KV_COPY");
    const char *checkpoint = getenv("XLANG_KV_CHECKPOINT");
    assert(path && copy && checkpoint);
    XlKvDatabase *db = xl_rocksdb_open(path, 1, 1, 0);
    assert(xl_rocksdb_valid(db));
    void *error = NULL;
    void *view = NULL;
    fail_allocate = 1;
    xl_rocksdb_checkpoint_open(db, &view, &error);
    assert(!view && !error && !fail_allocate && atomic_load(&db->references) == 1);
    xl_rocksdb_checkpoint_open(db, &view, &error);
    assert(view && !error && atomic_load(&db->references) == 2);

    void *options = NULL;
    fail_allocate = 1;
    xl_rocksdb_backup_options_create(copy, &options, &error);
    assert(!options && !error && !fail_allocate);
    xl_rocksdb_backup_options_create("/backups", &options, &error);
    assert(options && !error);
    XlRocksEnvironment *memory = xl_rocksdb_environment_create(1);
    assert(memory);
    xl_rocksdb_backup_environment(options, memory);
    xl_rocksdb_backup_environment(options, memory);
    assert(atomic_load(&memory->references) == 2);
    void *engine = NULL;
    fail_allocate = 1;
    xl_rocksdb_backup_configured(options, NULL, &engine, &error);
    assert(!engine && !error && !fail_allocate && atomic_load(&memory->references) == 2);
    xl_rocksdb_backup_configured(options, NULL, &engine, &error);
    assert(engine && !error && atomic_load(&memory->references) == 3);
    xl_rocksdb_environment_close(memory);
    xl_rocksdb_backup_options_close(options);
    assert(atomic_load(&memory->references) == 1);
    assert(!xl_rocksdb_put(db, "k", 1, "v", 1));
    assert(!xl_rocksdb_backup_create(engine, db, 1));
    void *info = xl_rocksdb_backup_info(engine);
    assert(xl_rocksdb_backup_count(info) == 1);
    xl_rocksdb_backup_close(engine);
    uint32_t id, files;
    int64_t timestamp;
    uint64_t size;
    xl_rocksdb_backup_entry(info, 0, &id, &timestamp, &size, &files);
    assert(id && files && timestamp && size);
    xl_rocksdb_backup_info_close(info);

#ifdef XL_ROCKSDB_COLUMN_EXPORT
    void *family = xl_rocksdb_family_default(db);
    assert(family);
    void *metadata = NULL;
    xl_rocksdb_export_family(view, family, copy, &metadata, &error);
    assert(metadata && !error);
    rocksdb_livefiles_t *exported = rocksdb_export_import_files_metadata_get_files(metadata);
    assert(rocksdb_livefiles_count(exported) == 1);
    printf("native export entries=%llu\n", (unsigned long long)rocksdb_livefiles_entries(exported, 0));
    rocksdb_livefiles_destroy(exported);
    void *created = NULL;
    fail_allocate = 1;
    xl_rocksdb_import_family(db, "not-created", metadata, 0, &created, &error);
    assert(!created && !error && !fail_allocate);
    xl_rocksdb_metadata_close(metadata);
    xl_rocksdb_family_close(family);
#endif
    xl_rocksdb_close(db);
    assert(!xl_rocksdb_checkpoint_save(view, checkpoint, 0));
    void *status = xl_rocksdb_checkpoint_save(view, checkpoint, 0);
    assert(status && *xl_rocksdb_status_message(status));
    xl_rocksdb_status_dispose(status);
    xl_rocksdb_checkpoint_close(view);
    db = xl_rocksdb_open(path, 0, 0, 0);
    assert(xl_rocksdb_valid(db));
    xl_rocksdb_close(db);
    puts("RocksDB recovery ownership and allocation failures ok");
    return 0;
}
