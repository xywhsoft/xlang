#include "../include/rocksdb_options_abi.h"

/* The C wrapper stores Slice objects inside rocksdb_readoptions_t, with
 * borrowed pointers to each key or timestamp. An iterator must keep both
 * the wrapper and the bytes alive, even if the caller resets its options. */
typedef struct {
    size_t size;
    char data[];
} RocksReadSpan;

typedef struct XlRocksRead {
    rocksdb_readoptions_t *native;
    atomic_size_t references;
    XlRocksSnapshot *snapshot;
    RocksReadSpan *lower;
    RocksReadSpan *upper;
    RocksReadSpan *timestamp;
    RocksReadSpan *start;
    unsigned char auto_readahead;
#ifndef _WIN32
    unsigned char managed;
#endif
} XlRocksRead;

void *xl_rocksdb_read_create(void)
{
    XlRocksRead *o = calloc(1, sizeof(*o));
    if (!o) return NULL;
    o->native = rocksdb_readoptions_create();
    if (!o->native) {
        free(o);
        return NULL;
    }
    atomic_init(&o->references, 1);
    o->auto_readahead = 1;
    return o;
}

static XlRocksRead *retain_read_options(XlRocksRead *o)
{
    if (o) atomic_fetch_add_explicit(&o->references, 1, memory_order_relaxed);
    return o;
}

void xl_rocksdb_read_close(void *handle)
{
    XlRocksRead *o = handle;
    if (!o || atomic_fetch_sub_explicit(&o->references, 1, memory_order_acq_rel) != 1) return;
    rocksdb_readoptions_destroy(o->native);
    xl_rocksdb_snapshot_close(o->snapshot);
    free(o->lower);
    free(o->upper);
    free(o->timestamp);
    free(o->start);
    free(o);
}

rocksdb_readoptions_t *xl_rocksdb_read_native(void *handle)
{
    return ((XlRocksRead *)handle)->native;
}

int xl_rocksdb_read_compatible(void *handle, void *database)
{
    XlRocksRead *o = handle;
    return !o->snapshot || o->snapshot->database == database;
}

int xl_rocksdb_read_valid_range(void *handle)
{
    XlRocksRead *o = handle;
    return !o->start || (o->timestamp && o->start->size == o->timestamp->size);
}

void xl_rocksdb_read_snapshot(void *handle, void *view)
{
    XlRocksRead *o = handle;
    XlRocksSnapshot *snapshot = view;
    if (snapshot) atomic_fetch_add_explicit(&snapshot->references, 1, memory_order_relaxed);
    rocksdb_readoptions_set_snapshot(o->native, snapshot ? snapshot->native : NULL);
    xl_rocksdb_snapshot_close(o->snapshot);
    o->snapshot = snapshot;
}

void xl_rocksdb_read_auto_readahead(void *handle, int enabled)
{
    XlRocksRead *o = handle;
    o->auto_readahead = enabled != 0;
    rocksdb_readoptions_set_auto_readahead_size(o->native, o->auto_readahead);
}

#ifndef _WIN32
void xl_rocksdb_read_managed(void *handle, int enabled)
{
    XlRocksRead *o = handle;
    o->managed = enabled != 0;
    rocksdb_readoptions_set_managed(o->native, o->managed);
}
#endif

static RocksReadSpan *read_span_copy(const char *src, size_t n)
{
    if (n > SIZE_MAX - sizeof(RocksReadSpan) - 1 || (n && !src)) return NULL;
    RocksReadSpan *span = malloc(sizeof(*span) + n + 1);
    if (span) {
        span->size = n;
        if (n) memcpy(span->data, src, n);
        span->data[n] = 0;
    }
    return span;
}

int xl_rocksdb_read_lower(void *handle, int present, const char *data, size_t size)
{
    XlRocksRead *o = handle;
    RocksReadSpan *span = present ? read_span_copy(data, size) : NULL;
    if (present && !span) return 0;
    rocksdb_readoptions_set_iterate_lower_bound(o->native, span ? span->data : NULL, span ? span->size : 0);
    free(o->lower);
    o->lower = span;
    return 1;
}

int xl_rocksdb_read_upper(void *handle, int present, const char *data, size_t size)
{
    XlRocksRead *o = handle;
    RocksReadSpan *span = present ? read_span_copy(data, size) : NULL;
    if (present && !span) return 0;
    rocksdb_readoptions_set_iterate_upper_bound(o->native, span ? span->data : NULL, span ? span->size : 0);
    free(o->upper);
    o->upper = span;
    return 1;
}

int xl_rocksdb_read_timestamp(void *handle, int present, const char *data, size_t size)
{
    XlRocksRead *o = handle;
    RocksReadSpan *span = present ? read_span_copy(data, size) : NULL;
    if (present && !span) return 0;
    rocksdb_readoptions_set_timestamp(o->native, span ? span->data : NULL, span ? span->size : 0);
    free(o->timestamp);
    o->timestamp = span;
    return 1;
}

int xl_rocksdb_read_start(void *handle, int present, const char *data, size_t size)
{
    XlRocksRead *o = handle;
    RocksReadSpan *span = present ? read_span_copy(data, size) : NULL;
    if (present && !span) return 0;
    rocksdb_readoptions_set_iter_start_ts(o->native, span ? span->data : NULL, span ? span->size : 0);
    free(o->start);
    o->start = span;
    return 1;
}

/* Only mutating options captured by a live iterator needs a copy. Keep
 * the original owner intact until all fields have been copied. */
void *xl_rocksdb_read_unique(void *handle)
{
    XlRocksRead *old = handle;
    if (atomic_load_explicit(&old->references, memory_order_acquire) == 1) return old;
    XlRocksRead *copy = xl_rocksdb_read_create();
    if (!copy) return NULL;
    if (old->lower && !xl_rocksdb_read_lower(copy, 1, old->lower->data, old->lower->size)) goto failed;
    if (old->upper && !xl_rocksdb_read_upper(copy, 1, old->upper->data, old->upper->size)) goto failed;
    if (old->timestamp && !xl_rocksdb_read_timestamp(copy, 1, old->timestamp->data, old->timestamp->size)) goto failed;
    if (old->start && !xl_rocksdb_read_start(copy, 1, old->start->data, old->start->size)) goto failed;
    if (old->snapshot) xl_rocksdb_read_snapshot(copy, old->snapshot);
    rocksdb_readoptions_t *dst = copy->native;
    rocksdb_readoptions_t *src = old->native;
    rocksdb_readoptions_set_verify_checksums(dst, rocksdb_readoptions_get_verify_checksums(src));
    rocksdb_readoptions_set_fill_cache(dst, rocksdb_readoptions_get_fill_cache(src));
    rocksdb_readoptions_set_read_tier(dst, rocksdb_readoptions_get_read_tier(src));
    rocksdb_readoptions_set_tailing(dst, rocksdb_readoptions_get_tailing(src));
    rocksdb_readoptions_set_readahead_size(dst, rocksdb_readoptions_get_readahead_size(src));
    rocksdb_readoptions_set_prefix_same_as_start(dst, rocksdb_readoptions_get_prefix_same_as_start(src));
    rocksdb_readoptions_set_pin_data(dst, rocksdb_readoptions_get_pin_data(src));
    rocksdb_readoptions_set_total_order_seek(dst, rocksdb_readoptions_get_total_order_seek(src));
    rocksdb_readoptions_set_max_skippable_internal_keys(dst, rocksdb_readoptions_get_max_skippable_internal_keys(src));
    rocksdb_readoptions_set_background_purge_on_iterator_cleanup(dst, rocksdb_readoptions_get_background_purge_on_iterator_cleanup(src));
    rocksdb_readoptions_set_ignore_range_deletions(dst, rocksdb_readoptions_get_ignore_range_deletions(src));
    rocksdb_readoptions_set_deadline(dst, rocksdb_readoptions_get_deadline(src));
    rocksdb_readoptions_set_io_timeout(dst, rocksdb_readoptions_get_io_timeout(src));
    rocksdb_readoptions_set_async_io(dst, rocksdb_readoptions_get_async_io(src));
    xl_rocksdb_read_auto_readahead(copy, old->auto_readahead);
#ifndef _WIN32
    xl_rocksdb_read_managed(copy, old->managed);
#endif
    xl_rocksdb_read_close(old);
    return copy;
failed:
    xl_rocksdb_read_close(copy);
    return NULL;
}

static rocksdb_readoptions_t *rocks_read_options(XlKvDatabase *db, XlRocksRead *o)
{
    return o ? o->native : db->read_options;
}

void *xl_rocksdb_get_into(void *database, void *settings, void *column, void *buffer, const char *key, size_t length)
{
    return rocks_buffer_read(database, column, rocks_read_options(database, settings), buffer, key, length);
}

void *xl_rocksdb_get_with(void *handle, void *settings, void *column, const char *key, size_t n)
{
    XlKvDatabase *db = handle;
    XlRocksFamily *family = column;
    rocksdb_readoptions_t *read = rocks_read_options(db, settings);
    if (!family) return read_value(db, read, key, n);
    XlKvResult *result = calloc(1, sizeof(*result));
    if (!result) return NULL;
    result->data = rocksdb_get_cf(db->database, read, family->native, key ? key : "", n,
                                  &result->length, &result->error);
    return result;
}

void xl_rocksdb_key_may_exist(void *handle, void *settings, void *column, const char *key, size_t n,
                              int fetch, int *possible, int *found, void **data, size_t *size)
{
    XlKvDatabase *db = handle;
    XlRocksFamily *family = column;
    rocksdb_readoptions_t *read = rocks_read_options(db, settings);
    unsigned char hit = 0;
    char *value = NULL;
    *size = 0;
    /* c.cc copies the timestamp argument into a temporary output string.
     * The requested read timestamp is carried by the read options. */
    *possible = family
        ? rocksdb_key_may_exist_cf(db->database, read, family->native, key ? key : "", n,
                                   &value, size, NULL, 0, fetch ? &hit : NULL)
        : rocksdb_key_may_exist(db->database, read, key ? key : "", n,
                                &value, size, NULL, 0, fetch ? &hit : NULL);
    /* DBImpl initializes value_found to true even for a definitive miss.
     * The C shim can then allocate an empty string. It is not a hit. */
    if (!*possible) {
        if (value) rocksdb_free(value);
        value = NULL;
        *size = 0;
        hit = 0;
    }
    *found = hit;
    *data = value;
}

void xl_rocksdb_pinned_with(void *database, void *settings, void *column, const char *key, size_t length,
                            void **out, void **failure)
{
    rocks_get_pinned(database, column, rocks_read_options(database, settings), key, length, out, failure);
}

int xl_rocksdb_multi_with(void *handle, void *database, void *settings, const XlRocksKey *keys, size_t count)
{
    return rocks_multi_read(handle, database, NULL, rocks_read_options(database, settings), 0, keys, count);
}

void *xl_rocksdb_iterator_with(void *database, void *settings, void *column)
{
    XlRocksIterator *iterator = create_rocks_iterator(database, column, NULL, rocks_read_options(database, settings));
    if (iterator) iterator->settings = retain_read_options(settings);
    return iterator;
}

void *xl_rocksdb_iterator_refresh(void *handle)
{
    char *error = NULL;
    rocksdb_iter_refresh(((XlRocksIterator *)handle)->native, &error);
    return error;
}

int xl_rocksdb_iterator_has_timestamp(void *handle)
{
    XlRocksRead *o = ((XlRocksIterator *)handle)->settings;
    return o && o->timestamp;
}

void xl_rocksdb_iterator_timestamp(void *handle, xbytesview *out)
{
    XlRocksIterator *iterator = handle;
    size_t n = 0;
    const char *ts;
#ifdef _WIN32
    if (iterator->settings->start) {
        rocksdb_slice_t s = rocksdb_iter_timestamp_slice(iterator->native);
        ts = s.data;
        n = s.size;
    } else
#endif
    {
        ts = rocksdb_iter_timestamp(iterator->native, &n);
    }
    *out = (xbytesview){(const unsigned char *)(n ? ts : ""), n};
}

/* With iter_start_ts, DBIter::key returns an internal key. Its final
 * eight bytes encode (sequence << 8) | type, after the timestamp. */
static size_t history_suffix(const XlRocksIterator *iterator)
{
    const XlRocksRead *o = iterator->settings;
    return o && o->start ? o->start->size + 8 : 0;
}

void xl_rocksdb_iterator_user_key(void *handle, xbytesview *out)
{
    XlRocksIterator *iterator = handle;
    size_t n = 0;
    const char *key = rocksdb_iter_key(iterator->native, &n);
    size_t suffix = history_suffix(iterator);
    if (n >= suffix) n -= suffix;
    *out = (xbytesview){(const unsigned char *)(n ? key : ""), n};
}

void xl_rocksdb_iterator_version(void *handle, uint64_t *sequence, int *kind)
{
    XlRocksIterator *iterator = handle;
    *sequence = 0;
    *kind = -1;
    size_t suffix = history_suffix(iterator);
    if (!suffix) return;
    size_t n = 0;
    const unsigned char *key = (const unsigned char *)rocksdb_iter_key(iterator->native, &n);
    if (n < suffix) return;
    *kind = key[n - 8];
    for (unsigned i = 0; i < 7; ++i) *sequence |= (uint64_t)key[n - 7 + i] << (8 * i);
}

typedef struct {
    size_t count;
    rocksdb_column_family_handle_t **columns;
    rocksdb_iterator_t **native;
    XlRocksFamily *families[];
} XlRocksIteratorGroup;

void *xl_rocksdb_iterators_create(size_t count)
{
    size_t stride = sizeof(XlRocksFamily *) + sizeof(rocksdb_column_family_handle_t *) + sizeof(rocksdb_iterator_t *);
    if (!count || count > (SIZE_MAX - sizeof(XlRocksIteratorGroup)) / stride) return NULL;
    XlRocksIteratorGroup *group = calloc(1, sizeof(*group) + count * stride);
    if (!group) return NULL;
    group->count = count;
    group->columns = (void *)(group->families + count);
    group->native = (void *)(group->columns + count);
    return group;
}

void xl_rocksdb_iterators_set(void *handle, size_t index, void *family)
{
    XlRocksIteratorGroup *group = handle;
    group->families[index] = family;
    group->columns[index] = group->families[index]->native;
}

void *xl_rocksdb_iterators_open(void *handle, void *database, void *settings)
{
    XlRocksIteratorGroup *group = handle;
    XlKvDatabase *db = database;
    char *error = NULL;
    rocksdb_create_iterators(db->database, rocks_read_options(db, settings), group->columns,
                             group->native, group->count, &error);
    return error;
}

void *xl_rocksdb_iterators_take(void *handle, size_t index, void *settings)
{
    XlRocksIteratorGroup *group = handle;
    if (index >= group->count || !group->native[index]) return NULL;
    XlRocksIterator *iterator = calloc(1, sizeof(*iterator));
    if (!iterator) return NULL;
    iterator->native = group->native[index];
    group->native[index] = NULL;
    iterator->family = group->families[index];
    iterator->database = iterator->family->database;
    iterator->settings = retain_read_options(settings);
    atomic_fetch_add_explicit(&iterator->family->references, 1, memory_order_relaxed);
    retain_rocks_database(iterator->database);
    return iterator;
}

void xl_rocksdb_iterators_close(void *handle)
{
    XlRocksIteratorGroup *group = handle;
    if (!group) return;
    for (size_t i = 0; i < group->count; ++i) {
        if (group->native[i]) rocksdb_iter_destroy(group->native[i]);
    }
    free(group);
}

typedef struct {
    size_t count;
    XlKvDatabase *database;
    char **errors;
    rocksdb_pinnableslice_t *slices[];
} XlRocksPinBatch;

void *xl_rocksdb_pin_batch(void *database, void *settings, void *column, int sorted,
                           const XlRocksScanKey *keys, size_t count)
{
    XlKvDatabase *db = database;
    XlRocksFamily *family = column;
    rocksdb_readoptions_t *read = rocks_read_options(db, settings);
    size_t max_stride = sizeof(rocksdb_pinnableslice_t *) + sizeof(char *) + sizeof(const char *) + sizeof(size_t);
    if (!count || !keys || count > (SIZE_MAX - sizeof(XlRocksPinBatch)) / max_stride) return NULL;
#ifdef _WIN32
    /* 11.1.1 can consume the translated slice array directly. Normalise
     * empty keys through the portable path so C++ never sees a null key. */
    int direct = 1;
    for (size_t i = 0; i < count; ++i) {
        if (!keys[i].size) {
            direct = 0;
            break;
        }
    }
#else
    const int direct = 0;
#endif
    size_t stride = sizeof(rocksdb_pinnableslice_t *) + sizeof(char *) +
                    (direct ? 0 : sizeof(const char *) + sizeof(size_t));
    XlRocksPinBatch *batch = calloc(1, sizeof(*batch) + count * stride);
    if (!batch) return NULL;
    batch->count = count;
    batch->errors = (void *)(batch->slices + count);
    batch->database = db;
    rocksdb_column_family_handle_t *cf = family ? family->native : rocksdb_get_default_column_family_handle(db->database);
    if (!cf) {
        free(batch);
        return NULL;
    }
    retain_rocks_database(db);
#ifdef _WIN32
    if (direct) {
        rocksdb_batched_multi_get_cf_slice(db->database, read, cf, count, keys,
                                           batch->slices, batch->errors, sorted != 0);
    } else
#endif
    {
        const char **data = (void *)(batch->errors + count);
        size_t *lengths = (void *)(data + count);
        for (size_t i = 0; i < count; ++i) {
            data[i] = keys[i].data ? keys[i].data : "";
            lengths[i] = keys[i].size;
        }
        rocksdb_batched_multi_get_cf(db->database, read, cf, count, data, lengths,
                                     batch->slices, batch->errors, sorted != 0);
    }
    if (!family) rocksdb_column_family_handle_destroy(cf);
    return batch;
}

void *xl_rocksdb_pin_batch_error(void *handle, size_t index)
{
    return ((XlRocksPinBatch *)handle)->errors[index];
}

void xl_rocksdb_pin_batch_take(void *handle, size_t index, void **pin, void **failure)
{
    XlRocksPinBatch *batch = handle;
    rocksdb_pinnableslice_t *slice = batch->slices[index];
    batch->slices[index] = NULL;
    adopt_pin(batch->database, slice, NULL, pin, failure);
}

void xl_rocksdb_pin_batch_close(void *handle)
{
    XlRocksPinBatch *batch = handle;
    if (!batch) return;
    for (size_t i = 0; i < batch->count; ++i) {
        if (batch->slices[i]) rocksdb_pinnableslice_destroy(batch->slices[i]);
        if (batch->errors[i]) rocksdb_free(batch->errors[i]);
    }
    xl_rocksdb_close(batch->database);
    free(batch);
}

void *xl_rocksdb_put_with(void *database, rocksdb_writeoptions_t *options, void *column,
                          const char *key, size_t n, const char *value, size_t size)
{
    XlKvDatabase *db = database;
    XlRocksFamily *family = column;
    if (!family) return put_with_options(db, options, key, n, value, size);
    char *error = NULL;
    rocksdb_put_cf(db->database, options, family->native, key ? key : "", n, value ? value : "", size, &error);
    return error;
}

void *xl_rocksdb_merge_with(void *database, rocksdb_writeoptions_t *options, void *column,
                            const char *key, size_t n, const char *value, size_t size)
{
    XlKvDatabase *db = database;
    XlRocksFamily *family = column;
    char *error = NULL;
    if (family) rocksdb_merge_cf(db->database, options, family->native, key ? key : "", n,
                                 value ? value : "", size, &error);
    else rocksdb_merge(db->database, options, key ? key : "", n, value ? value : "", size, &error);
    return error;
}

void *xl_rocksdb_remove_with(void *database, rocksdb_writeoptions_t *options, void *column,
                             const char *key, size_t n)
{
    XlKvDatabase *db = database;
    XlRocksFamily *family = column;
    if (!family) return remove_with_options(db, options, key, n);
    char *error = NULL;
    rocksdb_delete_cf(db->database, options, family->native, key ? key : "", n, &error);
    return error;
}

void *xl_rocksdb_single_delete(void *database, rocksdb_writeoptions_t *options, void *column,
                               const char *key, size_t n)
{
    XlKvDatabase *db = database;
    XlRocksFamily *family = column;
    if (!options) options = db->write_options;
    char *error = NULL;
    if (family) rocksdb_singledelete_cf(db->database, options, family->native, key ? key : "", n, &error);
    else rocksdb_singledelete(db->database, options, key ? key : "", n, &error);
    return error;
}

void *xl_rocksdb_remove_range_with(void *database, rocksdb_writeoptions_t *options, void *column,
                                   const char *start, size_t n, const char *limit, size_t size)
{
    XlKvDatabase *db = database;
    XlRocksFamily *family = column;
    char *error = NULL;
    rocksdb_delete_range_cf(db->database, options, family->native, start ? start : "", n,
                            limit ? limit : "", size, &error);
    return error;
}

int xl_rocksdb_write_with(void *database, rocksdb_writeoptions_t *options, void *operation, void **failure)
{
    XlKvDatabase *db = database;
    XlRocksBatch *batch = operation;
    *failure = NULL;
    if (batch->database && batch->database != db) return 0;
    char *error = NULL;
    rocksdb_write(db->database, options, batch->native, &error);
    *failure = error;
    return 1;
}

void *xl_rocksdb_indexed_write_with(void *database, rocksdb_writeoptions_t *options, void *operation)
{
    XlKvDatabase *db = database;
    XlRocksIndexed *batch = operation;
    char *error = NULL;
    rocksdb_write_writebatch_wi(db->database, options, batch->native, &error);
    return error;
}
