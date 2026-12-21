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

static int fail_calloc;

static void *fixture_calloc(size_t count, size_t size)
{
    if (fail_calloc) {
        fail_calloc = 0;
        return NULL;
    }
    return calloc(count, size);
}

#define XL_KV_ROCKSDB
#define calloc fixture_calloc
#define malloc fixture_malloc
#include "../native/kv_binding.c"
#undef calloc
#undef malloc

// These filters are lifetime sentinels only. Neither is installed in the engine.
static void count_release(void *opaque)
{
    ++*(int *)opaque;
}

int main(void)
{
    const char *path = getenv("XLANG_KV_PATH");
    assert(path && *path);
    const char *names[] = {"default", "child"};
    void *opened = xl_rocksdb_columns_open(path, 1, 1, 0, 0, 0, names, 2);
    assert(opened);
    void *database = xl_rocksdb_columns_database(opened);
    assert(database);
    int released = 0;
    void *raw = rocksdb_compactionfilter_create(&released, count_release, NULL, NULL);
    assert(raw);
    fail_malloc = 1;
    assert(!xl_rocksdb_shared_take(raw) && !fail_malloc && released == 1);
    raw = rocksdb_compactionfilter_create(&released, count_release, NULL, NULL);
    void *owner = xl_rocksdb_shared_take(raw);
    assert(owner && xl_rocksdb_shared_native(owner) == raw);
    fail_malloc = 1;
    assert(!xl_rocksdb_shared_pin(database, owner, 0) && !fail_malloc);
    assert(xl_rocksdb_shared_pin(database, owner, 0));
    fail_malloc = 1;
    assert(xl_rocksdb_shared_pin(database, owner, 0) && fail_malloc);
    fail_malloc = 0;
    xl_rocksdb_shared_release(owner);
    assert(released == 1);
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

    const char *batch[] = {"zone-A", "zone-B", "child"};
    void *pending = NULL;
    fail_calloc = 1;
    xl_rocksdb_family_create_defaults(database, batch, 3, &pending, &error);
    assert(!pending && !error && !fail_calloc);
    xl_rocksdb_family_create_defaults(database, batch, 3, &pending, &error);
    assert(pending && error && xl_rocksdb_created_count(pending) == 2);
    xl_rocksdb_free_text(error);
    assert(!xl_rocksdb_columns_take(pending, 2));
    fail_malloc = 1;
    assert(!xl_rocksdb_columns_take(pending, 0) && !fail_malloc);
    void *zone = xl_rocksdb_columns_take(pending, 0);
    assert(zone && !xl_rocksdb_columns_take(pending, 0));
    /* Leave the second handle unclaimed. Disposing the group releases it. */
    xl_rocksdb_columns_dispose(pending);
    void *buffer = NULL;
    size_t length = 0;
    xl_rocksdb_family_name(zone, &buffer, &length);
    assert(buffer && length == 6);
    xstrview name;
    xl_rocksdb_family_name_view(buffer, length, &name);
    assert(name.Size == 6 && !memcmp(name.Data, "zone-A", name.Size));
    xl_rocksdb_free_text(buffer);
    assert(!xl_rocksdb_family_drop(zone));
    xl_rocksdb_family_close(zone);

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
    assert(released == 1);
    xl_rocksdb_iterator_close(iterator);
    assert(released == 2);
    const char *reopen[] = {"default", "child", "zone-B"};
    database = xl_rocksdb_columns_open(path, 0, 0, 0, 0, 0, reopen, 3);
    assert(database);
    opened = xl_rocksdb_columns_database(database);
    assert(opened);
    xl_rocksdb_close(opened);
    xl_rocksdb_columns_dispose(database);
    puts("RocksDB column adoption, partial groups and allocation failure ok");
    return 0;
}
