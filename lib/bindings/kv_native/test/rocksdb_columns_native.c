#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fail_malloc;

static void *fixture_malloc(size_t size)
{
    if (fail_malloc) {
        fail_malloc = 0;
        return NULL;
    }
    return malloc(size);
}

#define XL_KV_ROCKSDB
#define malloc fixture_malloc
#include "../native/kv_binding.c"
#undef malloc

int main(void)
{
    const char *path = getenv("XLANG_KV_PATH");
    assert(path && *path);
    const char *names[] = {"default", "child"};
    void *opened = xl_rocksdb_columns_open(path, 1, 1, 0, 0, 0, names, 2);
    assert(opened);
    void *database = xl_rocksdb_columns_database(opened);
    assert(database);
    fail_malloc = 1;
    assert(!xl_rocksdb_columns_take(opened, 1) && !fail_malloc);
    void *family = xl_rocksdb_columns_take(opened, 1);
    assert(family && !xl_rocksdb_columns_take(opened, 1));
    xl_rocksdb_columns_dispose(opened);

    void *other = NULL;
    void *error = NULL;
    fail_malloc = 1;
    xl_rocksdb_family_create(database, "uncommitted", &other, &error);
    assert(!other && !error && !fail_malloc);
    xl_rocksdb_family_create(database, "child", &other, &error);
    assert(!other && error);
    xl_rocksdb_free_text(error);
    xl_rocksdb_family_create(database, "uncommitted", &other, &error);
    assert(other && !error);
    assert(!xl_rocksdb_family_drop(other));
    xl_rocksdb_family_close(other);

    assert(!xl_rocksdb_family_put(family, "key", 3, "old", 3));
    void *snapshot = xl_rocksdb_snapshot_create(database);
    assert(snapshot);
    assert(!xl_rocksdb_family_put(family, "key", 3, "new", 3));
    void *iterator = xl_rocksdb_iterator_create(database, family, snapshot);
    assert(iterator);
    xl_rocksdb_close(database);
    xl_rocksdb_snapshot_close(snapshot);
    xl_rocksdb_family_close(family);
    xl_rocksdb_iterator_first(iterator);
    xbytesview observed = {0};
    assert(xl_rocksdb_iterator_valid(iterator));
    xl_rocksdb_iterator_value(iterator, 0, &observed);
    assert(observed.Size == 3 && !memcmp(observed.Data, "old", observed.Size));
    xl_rocksdb_iterator_close(iterator);
    database = xl_rocksdb_columns_open(path, 0, 0, 0, 0, 0, names, 2);
    assert(database);
    opened = xl_rocksdb_columns_database(database);
    assert(opened);
    xl_rocksdb_close(opened);
    xl_rocksdb_columns_dispose(database);
    puts("RocksDB column adoption, duplicate and allocation failure ok");
    return 0;
}
