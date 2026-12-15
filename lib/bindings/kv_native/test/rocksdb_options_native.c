#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fail_at;

static void *options_malloc(size_t size)
{
    if (fail_at && --fail_at == 0) return NULL;
    return malloc(size);
}

static void *options_calloc(size_t count, size_t size)
{
    if (fail_at && --fail_at == 0) return NULL;
    return calloc(count, size);
}

#define XL_KV_ROCKSDB
#define malloc options_malloc
#define calloc options_calloc
#include "../native/kv_binding.c"
#undef malloc
#undef calloc

static void clone_failures(XlKvDatabase *db)
{
    fail_at = 1;
    assert(!xl_rocksdb_read_create() && !fail_at);
    XlRocksRead *o = xl_rocksdb_read_create();
    assert(o && xl_rocksdb_read_unique(o) == o);
    XlRocksSnapshot *snapshot = xl_rocksdb_snapshot_create(db);
    assert(snapshot);
    xl_rocksdb_read_snapshot(o, snapshot);
    xl_rocksdb_snapshot_close(snapshot);
    assert(xl_rocksdb_read_lower(o, 1, NULL, 0));
    char bound[] = "z\0z";
    assert(xl_rocksdb_read_upper(o, 1, bound, 3));
    bound[0] = 'a';
    assert(xl_rocksdb_read_timestamp(o, 1, "12345678", 8));
    assert(xl_rocksdb_read_start(o, 1, "01234567", 8));
    assert(xl_rocksdb_read_valid_range(o));
    assert(!xl_rocksdb_read_lower(o, 1, "a", SIZE_MAX));
    fail_at = 1;
    assert(!xl_rocksdb_read_upper(o, 1, "y", 1) && !fail_at);
    assert(o->upper->size == 3 && o->upper->data[0] == 'z' && o->lower && !o->lower->size);
    rocksdb_readoptions_set_deadline(o->native, UINT64_C(8000000000000000));
    xl_rocksdb_read_auto_readahead(o, 0);
    retain_read_options(o);
    for (int i = 1; i <= 5; ++i) {
        fail_at = i;
        assert(!xl_rocksdb_read_unique(o) && !fail_at);
        assert(atomic_load(&o->references) == 2 && atomic_load(&o->snapshot->references) == 1);
    }
    XlRocksRead *copy = xl_rocksdb_read_unique(o);
    assert(copy && copy != o && copy->upper != o->upper && copy->start != o->start);
    assert(copy->snapshot == o->snapshot && atomic_load(&copy->snapshot->references) == 2);
    assert(!copy->auto_readahead && !memcmp(copy->upper->data, "z\0z", 3));
    xl_rocksdb_read_close(o);
    assert(rocksdb_readoptions_get_deadline(copy->native) == UINT64_C(8000000000000000));
    assert(!memcmp(copy->timestamp->data, "12345678", 8));
    xl_rocksdb_read_close(copy);
}

static XlRocksIterator *partial_iterators(XlKvDatabase *db, XlRocksFamily *cf)
{
    XlRocksRead *read = xl_rocksdb_read_create();
    assert(read && xl_rocksdb_read_upper(read, 1, "b", 1));
    fail_at = 1;
    assert(!xl_rocksdb_iterator_with(db, read, cf) && !fail_at);
    assert(atomic_load(&read->references) == 1);
    assert(!xl_rocksdb_iterators_create(SIZE_MAX));
    fail_at = 1;
    assert(!xl_rocksdb_iterators_create(2) && !fail_at);
    void *group = xl_rocksdb_iterators_create(2);
    assert(group);
    xl_rocksdb_iterators_set(group, 0, cf);
    xl_rocksdb_iterators_set(group, 1, cf);
    assert(!xl_rocksdb_iterators_open(group, db, read));
    fail_at = 1;
    assert(!xl_rocksdb_iterators_take(group, 0, read) && !fail_at);
    XlRocksIterator *iterator = xl_rocksdb_iterators_take(group, 0, read);
    assert(iterator && !xl_rocksdb_iterators_take(group, 0, read));
    assert(!xl_rocksdb_iterators_take(group, 2, read));
    xl_rocksdb_iterators_close(group);
    xl_rocksdb_read_close(read);
    return iterator;
}

static XlRocksPin *partial_pins(XlKvDatabase *db, XlRocksFamily *cf)
{
    XlRocksScanKey keys[] = {{"a", 1}, {"a", 1}, {"b", 1}};
    assert(!xl_rocksdb_pin_batch(db, NULL, cf, 0, keys, SIZE_MAX));
    fail_at = 1;
    assert(!xl_rocksdb_pin_batch(db, NULL, cf, 0, keys, 3) && !fail_at);
    XlRocksPinBatch *batch = xl_rocksdb_pin_batch(db, NULL, cf, 1, keys, 3);
    assert(batch && batch->slices[0] && batch->slices[1] && batch->slices[2]);
    void *pin, *failure;
    fail_at = 1;
    xl_rocksdb_pin_batch_take(batch, 0, &pin, &failure);
    assert(!fail_at && !pin && failure == &rocks_no_memory && !batch->slices[0]);
    xl_rocksdb_pin_batch_take(batch, 1, &pin, &failure);
    assert(pin && !failure && !batch->slices[1]);
    xl_rocksdb_pin_batch_close(batch);
    return pin;
}

int main(void)
{
    const char *path = getenv("XLANG_KV_PATH");
    assert(path);
    XlKvDatabase *db = xl_rocksdb_open(path, 1, 1, 0);
    assert(db && xl_rocksdb_valid(db));
    assert(!xl_rocksdb_put(db, "a", 1, "1\0", 2));
    assert(!xl_rocksdb_put(db, "b", 1, "2", 1));
    int possible, found;
    size_t length;
    void *data;
    xl_rocksdb_key_may_exist(db, NULL, NULL, "absent", 6, 1, &possible, &found, &data, &length);
    assert(!possible && !found && !data && !length);
    clone_failures(db);
    XlRocksFamily *cf = xl_rocksdb_family_default(db);
    assert(cf);
    XlRocksIterator *iterator = partial_iterators(db, cf);
    XlRocksPin *pin = partial_pins(db, cf);
    xl_rocksdb_family_close(cf);
    xl_rocksdb_close(db);
    xl_rocksdb_iterator_last(iterator);
    assert(xl_rocksdb_iterator_valid(iterator));
    xbytesview key;
    xl_rocksdb_iterator_user_key(iterator, &key);
    assert(key.Size == 1 && key.Data[0] == 'a');
    xl_rocksdb_iterator_close(iterator);
    assert(xl_rocksdb_pin_size(pin) == 2);
    xl_rocksdb_pin_close(pin);
    puts("RocksDB options copy and partial ownership ok");
    return 0;
}
