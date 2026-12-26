#include "../include/rocksdb_indexed_abi.h"

typedef struct XlRocksIndexed {
    rocksdb_writebatch_wi_t *native;
    rocksdb_comparator_t *comparator;
    XlKvDatabase *database;
    XlRocksIterator *views;
    size_t references;
    size_t maximum;
    int extended;
    int custom;
} XlRocksIndexed;

static void index_comparator_close(void *state) { (void)state; }

static const char *index_comparator_name(void *state)
{
    (void)state;
    return "leveldb.BytewiseComparator";
}

static int index_compare(void *state, const char *a, size_t n, const char *b, size_t m)
{
    (void)state;
    size_t size = n < m ? n : m;
    int cmp = size ? memcmp(a, b, size) : 0;
    return cmp ? cmp : (n > m) - (n < m);
}

typedef struct {
    XlRocksIndexCompare compare;
    void *context;
    XlRocksIndexOwner owner;
    int active;
    int failed;
} IndexedComparison;

static int indexed_custom_compare(void *state, const char *a, size_t n, const char *b, size_t m)
{
    IndexedComparison *cmp = state;
    if (cmp->failed) return index_compare(NULL, a, n, b, m);
    cmp->active = 1;
    int result = cmp->compare(a, n, b, m, cmp->context);
    cmp->active = 0;
    /* Failure cannot be propagated through the C++ comparator. Refuse
     * subsequent use of an index whose ordering is no longer guaranteed. */
    if (result < -1 || result > 1) {
        cmp->failed = 1;
        return index_compare(NULL, a, n, b, m);
    }
    return result;
}

static const char *indexed_custom_name(void *state)
{
    (void)state;
    return "xlang.IndexedWriteBatch";
}

static void indexed_custom_release(void *state)
{
    IndexedComparison *cmp = state;
    cmp->owner.Drop(cmp->context);
}

void *xl_rocksdb_indexed_custom(size_t reserve, int overwrite, size_t maximum, size_t protection,
                               XlRocksIndexCompare compare, void *context, const XlRocksIndexOwner *owner)
{
    if (!compare || !context || !owner || !owner->Hold || !owner->Drop ||
        (protection != 0 && protection != 8)) return NULL;
    XlRocksIndexed *batch = calloc(1, sizeof(*batch) + sizeof(IndexedComparison));
    if (!batch) return NULL;
    if (!owner->Hold(context)) {
        free(batch);
        return NULL;
    }
    IndexedComparison *cmp = (void *)(batch + 1);
    *cmp = (IndexedComparison){compare, context, *owner, 0, 0};
    batch->custom = 1;
    batch->references = 1;
    batch->maximum = maximum;
    batch->comparator = rocksdb_comparator_create(cmp, indexed_custom_release, indexed_custom_compare,
                                                  indexed_custom_name);
    if (!batch->comparator) {
        indexed_custom_release(cmp);
        free(batch);
        return NULL;
    }
    batch->native = rocksdb_writebatch_wi_create_with_params(batch->comparator, reserve,
                                                            overwrite != 0, maximum, protection);
    if (!batch->native) {
        rocksdb_comparator_destroy(batch->comparator);
        free(batch);
        return NULL;
    }
    return batch;
}

int xl_rocksdb_indexed_state(void *handle)
{
    XlRocksIndexed *batch = handle;
    if (!batch || !batch->custom) return 0;
    IndexedComparison *cmp = (void *)(batch + 1);
    return cmp->active ? 1 : (cmp->failed ? -1 : 0);
}

int xl_rocksdb_indexed_cursor_state(void *handle)
{
    XlRocksIterator *it = handle;
    return xl_rocksdb_indexed_state(it->indexed);
}

void *xl_rocksdb_indexed_create(size_t reserve, int overwrite, size_t maximum, size_t protection)
{
    if (protection != 0 && protection != 8) return NULL;
    XlRocksIndexed *batch = calloc(1, sizeof(*batch));
    if (!batch) return NULL;
    batch->references = 1;
    batch->maximum = maximum;
    if (maximum || protection) {
        batch->comparator = rocksdb_comparator_create(NULL, index_comparator_close,
                                                      index_compare, index_comparator_name);
        if (batch->comparator)
            batch->native = rocksdb_writebatch_wi_create_with_params(batch->comparator, reserve,
                                                                    overwrite != 0, maximum, protection);
    } else {
        batch->native = rocksdb_writebatch_wi_create(reserve, overwrite != 0);
    }
    if (!batch->native) {
        if (batch->comparator) rocksdb_comparator_destroy(batch->comparator);
        free(batch);
        return NULL;
    }
    return batch;
}

void xl_rocksdb_indexed_close(void *handle)
{
    XlRocksIndexed *batch = handle;
    if (!batch || --batch->references) return;
    rocksdb_writebatch_wi_destroy(batch->native);
    if (batch->comparator) rocksdb_comparator_destroy(batch->comparator);
    xl_rocksdb_close(batch->database);
    free(batch);
}

void *xl_rocksdb_indexed_native(void *handle)
{
    return ((XlRocksIndexed *)handle)->native;
}

void *xl_rocksdb_indexed_owner(void *handle)
{
    return ((XlRocksIndexed *)handle)->database;
}

void xl_rocksdb_indexed_clear(void *handle)
{
    XlRocksIndexed *batch = handle;
    retire_rocks_iterators(&batch->views);
    rocksdb_writebatch_wi_clear(batch->native);
    xl_rocksdb_close(batch->database);
    batch->database = NULL;
    batch->extended = 0;
}

void xl_rocksdb_indexed_savepoint(void *handle)
{
    rocksdb_writebatch_wi_set_save_point(((XlRocksIndexed *)handle)->native);
}

void *xl_rocksdb_indexed_rollback(void *handle)
{
    XlRocksIndexed *batch = handle;
    char *error = NULL;
    retire_rocks_iterators(&batch->views);
    rocksdb_writebatch_wi_rollback_to_save_point(batch->native, &error);
    return error;
}

/* A managed comparator may close other public handles during an operation.
 * Keep the specific native dependencies alive until the last access. */
static void indexed_hold_inputs(XlKvDatabase *db, XlRocksFamily *family, XlRocksSnapshot *snapshot)
{
    if (db) retain_rocks_database(db);
    if (family) atomic_fetch_add_explicit(&family->references, 1, memory_order_relaxed);
    if (snapshot) atomic_fetch_add_explicit(&snapshot->references, 1, memory_order_relaxed);
}

static void indexed_drop_inputs(XlKvDatabase *db, XlRocksFamily *family, XlRocksSnapshot *snapshot)
{
    xl_rocksdb_snapshot_close(snapshot);
    xl_rocksdb_family_close(family);
    xl_rocksdb_close(db);
}

static size_t indexed_before(XlRocksIndexed *batch, XlRocksFamily *family)
{
    if (batch->custom) indexed_hold_inputs(NULL, family, NULL);
    retire_rocks_iterators(&batch->views);
    size_t size = 0;
    if (batch->maximum) rocksdb_writebatch_wi_data(batch->native, &size);
    return size;
}

static int indexed_after(XlRocksIndexed *batch, XlRocksFamily *family, size_t before, int extended)
{
    /* The C mutations discard Status. With a size cap a rejected mutation
     * leaves the byte count unchanged, even when overwriting an existing key. */
    if (batch->maximum) {
        size_t size;
        rocksdb_writebatch_wi_data(batch->native, &size);
        if (size <= before) {
            if (batch->custom) indexed_drop_inputs(NULL, family, NULL);
            return 0;
        }
    }
    if (family && !batch->database) {
        batch->database = family->database;
        retain_rocks_database(batch->database);
    }
    if (extended || family) batch->extended = 1;
    if (batch->custom) {
        indexed_drop_inputs(NULL, family, NULL);
        if (xl_rocksdb_indexed_state(batch) < 0) return -2;
    }
    return 1;
}

void *xl_rocksdb_indexed_write(void *db_handle, void *handle)
{
    XlKvDatabase *db = db_handle;
    XlRocksIndexed *batch = handle;
    char *error = NULL;
    rocksdb_write_writebatch_wi(db->database, db->write_options, batch->native, &error);
    return error;
}

static void *indexed_read(void *handle, void *database, void *column, void *view,
                            const char *key, size_t length)
{
    XlRocksIndexed *batch = handle;
    XlKvDatabase *db = database;
    XlRocksFamily *family = column;
    XlRocksSnapshot *snapshot = view;
    if (!db)
        return xl_rocksdb_index_get(batch->native, family, family ? family->database : batch->database,
                                    0, key, length);
    if (!snapshot) return xl_rocksdb_index_get(batch->native, family, db, 1, key, length);
    XlKvResult *result = calloc(1, sizeof(*result));
    if (!result) return NULL;
    if (!key) key = "";
    result->data = family
        ? rocksdb_writebatch_wi_get_from_batch_and_db_cf(batch->native, db->database, snapshot->options,
            family->native, key, length, &result->length, &result->error)
        : rocksdb_writebatch_wi_get_from_batch_and_db(batch->native, db->database, snapshot->options,
            key, length, &result->length, &result->error);
    return result;
}

void *xl_rocksdb_indexed_get(void *handle, void *database, void *column, void *view,
                            const char *key, size_t length)
{
    XlRocksIndexed *batch = handle;
    if (!batch->custom) return indexed_read(batch, database, column, view, key, length);
    indexed_hold_inputs(database, column, view);
    void *result = indexed_read(batch, database, column, view, key, length);
    indexed_drop_inputs(database, column, view);
    if (result && xl_rocksdb_indexed_state(batch) < 0) {
        xl_rocksdb_dispose(result);
        return NULL;
    }
    return result;
}

#ifdef XL_ROCKSDB_COLUMN_EXPORT
void xl_rocksdb_indexed_pin(void *handle, void *database, void *column, void *view,
                            const char *key, size_t length, void **out, void **failure)
{
    XlRocksIndexed *batch = handle;
    XlKvDatabase *db = database;
    XlRocksFamily *family = column;
    XlRocksSnapshot *snapshot = view;
    const rocksdb_readoptions_t *read = snapshot ? snapshot->options : db->read_options;
    char *err = NULL;
    if (!key) key = "";
    if (batch->custom) indexed_hold_inputs(db, family, snapshot);
    rocksdb_pinnableslice_t *pin = family
        ? rocksdb_writebatch_wi_get_pinned_from_batch_and_db_cf(batch->native, db->database,
            read, family->native, key, length, &err)
        : rocksdb_writebatch_wi_get_pinned_from_batch_and_db(batch->native, db->database,
            read, key, length, &err);
    if (batch->custom && xl_rocksdb_indexed_state(batch) < 0) {
        if (pin) rocksdb_pinnableslice_destroy(pin);
        if (err) rocksdb_free(err);
        *out = *failure = NULL;
    } else adopt_pin(db, pin, err, out, failure);
    if (batch->custom) indexed_drop_inputs(db, family, snapshot);
}
#endif

void *xl_rocksdb_indexed_iterator(void *handle, void *database, void *column, void *view)
{
    XlRocksIndexed *batch = handle;
    XlRocksFamily *family = column;
    XlRocksIterator *it = xl_rocksdb_iterator_create(database, column, view);
    if (!it) return NULL;
    /* The upstream constructor consumes the base iterator, including its
     * C wrapper. Reuse the binding's owner and its existing references. */
#ifdef XL_ROCKSDB_COLUMN_EXPORT
    if (view) {
        const rocksdb_readoptions_t *opts = ((XlRocksSnapshot *)view)->options;
        it->native = family
            ? rocksdb_writebatch_wi_create_iterator_with_base_cf_readopts(batch->native, it->native, family->native, opts)
            : rocksdb_writebatch_wi_create_iterator_with_base_readopts(batch->native, it->native, opts);
    } else
#endif
    {
        it->native = family
            ? rocksdb_writebatch_wi_create_iterator_with_base_cf(batch->native, it->native, family->native)
            : rocksdb_writebatch_wi_create_iterator_with_base(batch->native, it->native);
    }
    if (!it->native) {
        xl_rocksdb_iterator_close(it);
        return NULL;
    }
    it->indexed = batch;
    ++batch->references;
    link_rocks_iterator(&batch->views, it);
    return it;
}

int xl_rocksdb_indexed_put(void *handle, void *column, const char *key, size_t length, const char *data, size_t size)
{
    XlRocksIndexed *batch = handle;
    XlRocksFamily *family = column;
    size_t before = indexed_before(batch, family);
    if (!key) key = "";
    if (!data) data = "";
    if (family) rocksdb_writebatch_wi_put_cf(batch->native, family->native, key, length, data, size);
    else rocksdb_writebatch_wi_put(batch->native, key, length, data, size);
    return indexed_after(batch, family, before, 0);
}

int xl_rocksdb_indexed_merge(void *handle, void *column, const char *key, size_t length, const char *data, size_t size)
{
    XlRocksIndexed *batch = handle;
    XlRocksFamily *family = column;
    size_t before = indexed_before(batch, family);
    if (!key) key = "";
    if (!data) data = "";
    if (family) rocksdb_writebatch_wi_merge_cf(batch->native, family->native, key, length, data, size);
    else rocksdb_writebatch_wi_merge(batch->native, key, length, data, size);
    return indexed_after(batch, family, before, 1);
}

int xl_rocksdb_indexed_delete(void *handle, void *column, const char *key, size_t length)
{
    XlRocksIndexed *batch = handle;
    XlRocksFamily *family = column;
    size_t before = indexed_before(batch, family);
    if (!key) key = "";
    if (family) rocksdb_writebatch_wi_delete_cf(batch->native, family->native, key, length);
    else rocksdb_writebatch_wi_delete(batch->native, key, length);
    return indexed_after(batch, family, before, 0);
}

int xl_rocksdb_indexed_singledelete(void *handle, void *column, const char *key, size_t length)
{
    XlRocksIndexed *batch = handle;
    XlRocksFamily *family = column;
    size_t before = indexed_before(batch, family);
    if (!key) key = "";
    if (family) rocksdb_writebatch_wi_singledelete_cf(batch->native, family->native, key, length);
    else rocksdb_writebatch_wi_singledelete(batch->native, key, length);
    return indexed_after(batch, family, before, 1);
}

int xl_rocksdb_indexed_log(void *handle, const char *data, size_t size)
{
    XlRocksIndexed *batch = handle;
    size_t before = indexed_before(batch, NULL);
    rocksdb_writebatch_wi_put_log_data(batch->native, data ? data : "", size);
    return indexed_after(batch, NULL, before, 1);
}

typedef struct {
    const char **data;
    size_t *sizes;
} XlRocksParts;

static int indexed_parts(XlRocksParts *out, const XlRocksKey *parts, int count)
{
    if (count < 0 || (size_t)count > SIZE_MAX / (sizeof(char *) + sizeof(size_t))) return 0;
    size_t n = count ? (size_t)count : 1;
    out->data = malloc(n * (sizeof(char *) + sizeof(size_t)));
    if (!out->data) return 0;
    out->sizes = (void *)(out->data + n);
    for (int i = 0; i < count; ++i) {
        out->data[i] = parts[i].data ? parts[i].data : "";
        out->sizes[i] = parts[i].length;
    }
    return 1;
}

int xl_rocksdb_indexed_putv(void *handle, void *column, const XlRocksKey *keys, int nkeys,
                                 const XlRocksKey *values, int nvalues)
{
    XlRocksIndexed *batch = handle;
    XlRocksFamily *family = column;
    XlRocksParts key, value;
    if (!indexed_parts(&key, keys, nkeys)) return -1;
    if (!indexed_parts(&value, values, nvalues)) {
        free(key.data);
        return -1;
    }
    size_t before = indexed_before(batch, family);
    if (family)
        rocksdb_writebatch_wi_putv_cf(batch->native, family->native, nkeys, key.data, key.sizes,
            nvalues, value.data, value.sizes);
    else
        rocksdb_writebatch_wi_putv(batch->native, nkeys, key.data, key.sizes,
            nvalues, value.data, value.sizes);
    free(key.data);
    free(value.data);
    return indexed_after(batch, family, before, 0);
}

int xl_rocksdb_indexed_mergev(void *handle, void *column, const XlRocksKey *keys, int nkeys,
                                 const XlRocksKey *values, int nvalues)
{
    XlRocksIndexed *batch = handle;
    XlRocksFamily *family = column;
    XlRocksParts key, value;
    if (!indexed_parts(&key, keys, nkeys)) return -1;
    if (!indexed_parts(&value, values, nvalues)) {
        free(key.data);
        return -1;
    }
    size_t before = indexed_before(batch, family);
    if (family)
        rocksdb_writebatch_wi_mergev_cf(batch->native, family->native, nkeys, key.data, key.sizes,
            nvalues, value.data, value.sizes);
    else
        rocksdb_writebatch_wi_mergev(batch->native, nkeys, key.data, key.sizes,
            nvalues, value.data, value.sizes);
    free(key.data);
    free(value.data);
    return indexed_after(batch, family, before, 1);
}

int xl_rocksdb_indexed_deletev(void *handle, void *column, const XlRocksKey *keys, int nkeys)
{
    XlRocksIndexed *batch = handle;
    XlRocksFamily *family = column;
    XlRocksParts key;
    if (!indexed_parts(&key, keys, nkeys)) return -1;
    size_t before = indexed_before(batch, family);
    if (family)
        rocksdb_writebatch_wi_deletev_cf(batch->native, family->native, nkeys, key.data, key.sizes);
    else
        rocksdb_writebatch_wi_deletev(batch->native, nkeys, key.data, key.sizes);
    free(key.data);
    return indexed_after(batch, family, before, 0);
}

/* Public write batch format in db/write_batch.cc and db/dbformat.h. Only
 * accept the record types that WriteBatchWithIndex can produce here. */
enum { INDEX_DELETE = 0, INDEX_PUT = 1, INDEX_MERGE = 2, INDEX_LOG = 3, INDEX_SINGLE = 7 };

typedef struct {
    const unsigned char *next;
    const unsigned char *end;
    uint32_t remaining;
} IndexedReader;

typedef struct {
    int kind;
    uint32_t column;
    XlRocksKey key;
    XlRocksKey value;
} IndexedRecord;

static int indexed_reader(IndexedReader *reader, const char *data, size_t size)
{
    if (!data || size < 12) return 0;
    const unsigned char *p = (const unsigned char *)data;
    reader->next = p + 12;
    reader->end = p + size;
    reader->remaining = p[8] | ((uint32_t)p[9] << 8) | ((uint32_t)p[10] << 16) | ((uint32_t)p[11] << 24);
    return 1;
}

static int indexed_varint(IndexedReader *reader, uint32_t *value)
{
    *value = 0;
    for (unsigned shift = 0; shift <= 28 && reader->next < reader->end; shift += 7) {
        unsigned byte = *reader->next++;
        if (shift == 28 && byte > 15) return 0;
        *value |= (uint32_t)(byte & 127) << shift;
        if (!(byte & 128)) return 1;
    }
    return 0;
}

static int indexed_slice(IndexedReader *reader, XlRocksKey *slice)
{
    uint32_t length;
    if (!indexed_varint(reader, &length) || length > (size_t)(reader->end - reader->next)) return 0;
    slice->data = (const char *)reader->next;
    slice->length = length;
    reader->next += length;
    return 1;
}

enum { BATCH_CF_RANGE_TAG = 14, BATCH_RANGE_TAG = 15 };

static int read_batch_record(IndexedReader *reader, IndexedRecord *record, int allow_range)
{
    if (reader->next == reader->end) return reader->remaining ? -1 : 0;
    int tag = *reader->next++;
    *record = (IndexedRecord){tag, 0, {"", 0}, {"", 0}};
    if (tag == INDEX_LOG) return indexed_slice(reader, &record->value) ? 1 : -1;
    if (!reader->remaining) return -1;
    --reader->remaining;
    if (allow_range && (tag == BATCH_CF_RANGE_TAG || tag == BATCH_RANGE_TAG)) {
        record->kind = BATCH_RANGE_TAG;
        if (tag == BATCH_CF_RANGE_TAG && !indexed_varint(reader, &record->column)) return -1;
        return indexed_slice(reader, &record->key) && indexed_slice(reader, &record->value) ? 1 : -1;
    }
    if (tag > 8) return -1;
    if ((tag >= 4 && tag <= 6) || tag == 8) {
        if (!indexed_varint(reader, &record->column)) return -1;
        record->kind = tag == 8 ? INDEX_SINGLE : tag - 4;
    }
    if (!indexed_slice(reader, &record->key)) return -1;
    if ((record->kind == INDEX_PUT || record->kind == INDEX_MERGE) &&
        !indexed_slice(reader, &record->value)) return -1;
    return 1;
}

static int indexed_record(IndexedReader *reader, IndexedRecord *record)
{
    return read_batch_record(reader, record, 0);
}

typedef struct {
    XlRocksIndexVisitor visitor;
    void *context;
    int status;
} IndexedVisit;

static void indexed_visit_put(void *state, const char *key, size_t klen, const char *value, size_t vlen)
{
    IndexedVisit *visit = state;
    if (!visit->status)
        visit->status = visit->visitor(visit->context, key, klen, value, vlen, INDEX_PUT, 0);
}

static void indexed_visit_delete(void *state, const char *key, size_t klen)
{
    IndexedVisit *visit = state;
    if (!visit->status)
        visit->status = visit->visitor(visit->context, key, klen, "", 0, INDEX_DELETE, 0);
}

int xl_rocksdb_indexed_visit(void *handle, XlRocksIndexVisitor visitor, void *context)
{
    XlRocksIndexed *batch = handle;
    if (!batch->extended) {
        IndexedVisit state = {visitor, context, 0};
        rocksdb_writebatch_wi_iterate(batch->native, &state, indexed_visit_put, indexed_visit_delete);
        return state.status;
    }
    /* The C handler only reports ordinary puts and deletes, and in 11.1.1
     * wi_iterate leaves its log_data_ callback unset. Decode mixed batches
     * directly so all record kinds and column IDs survive. */
    size_t length;
    const char *data = rocksdb_writebatch_wi_data(batch->native, &length);
    IndexedReader reader;
    if (!indexed_reader(&reader, data, length)) return -1;
    IndexedRecord r;
    int status;
    while ((status = indexed_record(&reader, &r)) > 0) {
        int result = visitor(context, r.key.data, r.key.length, r.value.data, r.value.length, r.kind, r.column);
        if (result) return result;
    }
    return status;
}

void *xl_rocksdb_indexed_columns(int count)
{
    if (count <= 0 || (size_t)count > SIZE_MAX / sizeof(XlRocksFamily *)) return NULL;
    return calloc((size_t)count, sizeof(XlRocksFamily *));
}

int xl_rocksdb_indexed_column_set(void *list, int index, void *handle)
{
    XlRocksFamily **columns = list;
    XlRocksFamily *family = handle;
    if (index && columns[0]->database != family->database) return 0;
    columns[index] = family;
    return 1;
}

void xl_rocksdb_indexed_columns_close(void *list)
{
    free(list);
}

int xl_rocksdb_indexed_restore(void *handle, const char *data, size_t length, void *list, int count)
{
    IndexedReader reader;
    if (!indexed_reader(&reader, data, length)) return 0;
    /* Pessimistic transactions reserve one kTypeNoop (0x0d) for a
     * possible prepare marker. It is not a mutation. Consume this one
     * placeholder only when rebuilding an index, not when accepting raw
     * bytes for WriteBatch. Keep rejecting actual transaction records. */
    if (reader.next != reader.end && *reader.next == 0x0d) ++reader.next;
    XlRocksFamily **columns = list;
    IndexedRecord r;
    int status;
    while ((status = indexed_record(&reader, &r)) > 0) {
        XlRocksFamily *family = NULL;
        if (r.column) {
            for (int i = 0; i < count; ++i) {
                if (xl_rocksdb_family_id(columns[i]) == r.column) {
                    family = columns[i];
                    break;
                }
            }
            if (!family) return -1;
        }
        int accepted;
        switch (r.kind) {
        case INDEX_PUT:
            accepted = xl_rocksdb_indexed_put(handle, family, r.key.data, r.key.length, r.value.data, r.value.length);
            break;
        case INDEX_MERGE:
            accepted = xl_rocksdb_indexed_merge(handle, family, r.key.data, r.key.length, r.value.data, r.value.length);
            break;
        case INDEX_LOG:
            accepted = xl_rocksdb_indexed_log(handle, r.value.data, r.value.length);
            break;
        case INDEX_DELETE:
            accepted = xl_rocksdb_indexed_delete(handle, family, r.key.data, r.key.length);
            break;
        case INDEX_SINGLE:
            accepted = xl_rocksdb_indexed_singledelete(handle, family, r.key.data, r.key.length);
            break;
        default:
            return 0;
        }
        if (!accepted) return 0;
    }
    return status == 0;
}

typedef struct {
    const int *widths;
    int count;
} IndexedWidths;

static size_t indexed_width(void *state, uint32_t column)
{
    IndexedWidths *widths = state;
    (void)column;
    if (!widths->count) return SIZE_MAX;
    --widths->count;
    return (size_t)*widths->widths++;
}

void *xl_rocksdb_indexed_update_timestamps(void *handle, const int *widths, int count,
                                          const char *stamp, size_t size)
{
    XlRocksIndexed *batch = handle;
    IndexedWidths plan = {widths, count};
    /* RocksDB writes key suffixes in place. Validate every slice first,
     * including lengths, before allowing the first write. */
    size_t length;
    const char *data = rocksdb_writebatch_wi_data(batch->native, &length);
    IndexedReader reader;
    IndexedRecord r;
    int i = 0, status;
    if (!stamp || !size || !indexed_reader(&reader, data, length)) return &indexed_invalid_width;
    while ((status = indexed_record(&reader, &r)) > 0) {
        if (r.kind == INDEX_LOG) continue;
        if (i >= count || (widths[i] && ((size_t)widths[i] != size || size > r.key.length)))
            return &indexed_invalid_width;
        ++i;
    }
    if (status || i != count) return &indexed_invalid_width;
    retire_rocks_iterators(&batch->views);
    char *err = NULL, *rebuild = NULL;
    /* A same-length savepoint rollback rebuilds the index in the new key
     * order without discarding any entries or the caller's savepoints. */
    rocksdb_writebatch_wi_set_save_point(batch->native);
    rocksdb_writebatch_wi_update_timestamps(batch->native, stamp, size, &plan, indexed_width, &err);
    rocksdb_writebatch_wi_rollback_to_save_point(batch->native, &rebuild);
    if (err && rebuild) rocksdb_free(rebuild);
    return rocks_io_status(err ? err : rebuild);
}
