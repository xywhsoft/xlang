#include "../include/rocksdb_batch_abi.h"
#include <limits.h>

void *xl_rocksdb_batch_configured(size_t reserve, size_t maximum, size_t protection, size_t timestamp_size)
{
    if (protection && protection != 8) return NULL;
    XlRocksBatch *batch = calloc(1, sizeof(*batch));
    if (!batch) return NULL;
    batch->native = rocksdb_writebatch_create_with_params(reserve, maximum, protection, timestamp_size);
    if (!batch->native) {
        free(batch);
        return NULL;
    }
    batch->protected_keys = protection != 0;
    return batch;
}

int xl_rocksdb_batch_has_ranges(void *handle)
{
    return (((XlRocksBatch *)handle)->flags & BATCH_RANGE) != 0;
}

void xl_rocksdb_batch_data(void *handle, xbytesview *out)
{
    size_t size;
    const char *data = rocksdb_writebatch_data(((XlRocksBatch *)handle)->native, &size);
    *out = (xbytesview){(const unsigned char *)data, size};
}

int xl_rocksdb_batch_restore(const char *data, size_t size, void *mapping, int count, void **out)
{
    XlRocksFamily **families = mapping;
    *out = NULL;
    IndexedReader reader;
    if (!indexed_reader(&reader, data, size) || reader.remaining > INT_MAX) return 0;
    IndexedRecord r;
    unsigned flags = 0;
    int status;
    XlRocksFamily *owner = NULL;
    /* create_from stores arbitrary bytes without validating the record stream.
     * Check every field and column before publishing a batch to the SDK. */
    while ((status = read_batch_record(&reader, &r, 1)) > 0) {
        if (r.column) {
            XlRocksFamily *found = NULL;
            for (int i = 0; i < count; ++i) {
                if (xl_rocksdb_family_id(families[i]) == r.column) {
                    found = families[i];
                    break;
                }
            }
            if (!found || (owner && owner->database != found->database)) return -1;
            owner = found;
            flags |= BATCH_COLUMN;
        }
        if (r.kind == INDEX_MERGE) flags |= BATCH_COLUMN;
        if (r.kind == INDEX_SINGLE) flags |= BATCH_SINGLE;
        if (r.kind == INDEX_LOG) flags |= BATCH_LOG;
        if (r.kind == BATCH_RANGE_TAG) flags |= BATCH_RANGE;
    }
    if (status) return 0;
    XlRocksBatch *batch = calloc(1, sizeof(*batch));
    if (!batch) return -2;
    batch->native = rocksdb_writebatch_create_from(data, size);
    if (!batch->native) {
        free(batch);
        return -2;
    }
    batch->flags = flags;
    if (owner) {
        batch->database = owner->database;
        retain_rocks_database(batch->database);
    }
    *out = batch;
    return 1;
}

int xl_rocksdb_batch_savepoint(void *handle)
{
    XlRocksBatch *batch = handle;
    XlRocksBatchMark *mark = malloc(sizeof(*mark));
    if (!mark) return 0;
    *mark = (XlRocksBatchMark){batch->marks, batch->flags, batch->database != NULL};
    rocksdb_writebatch_set_save_point(batch->native);
    batch->marks = mark;
    return 1;
}

void *xl_rocksdb_batch_rollback(void *handle)
{
    XlRocksBatch *batch = handle;
    char *error = NULL;
    rocksdb_writebatch_rollback_to_save_point(batch->native, &error);
    XlRocksBatchMark *mark = batch->marks;
    if (!error && mark) {
        batch->flags = mark->flags;
        if (!mark->bound) {
            xl_rocksdb_close(batch->database);
            batch->database = NULL;
        }
        batch->marks = mark->previous;
        free(mark);
    }
    return error;
}

void *xl_rocksdb_batch_pop(void *handle)
{
    XlRocksBatch *batch = handle;
    char *error = NULL;
    rocksdb_writebatch_pop_save_point(batch->native, &error);
    XlRocksBatchMark *mark = batch->marks;
    if (!error && mark) {
        batch->marks = mark->previous;
        free(mark);
    }
    return error;
}

int xl_rocksdb_batch_log(void *handle, const char *blob, size_t length)
{
    XlRocksBatch *batch = handle;
    size_t before, after;
    rocksdb_writebatch_data(batch->native, &before);
    rocksdb_writebatch_put_log_data(batch->native, blob ? blob : "", length);
    rocksdb_writebatch_data(batch->native, &after);
    if (after == before) return -1;
    batch->flags |= BATCH_LOG;
    return 1;
}

int xl_rocksdb_batch_single(void *handle, void *column, const char *key, size_t length)
{
    XlRocksBatch *batch = handle;
    XlRocksFamily *family = column;
    if (!batch_accepts(batch, family)) return 0;
    int before = rocksdb_writebatch_count(batch->native);
    if (family) rocksdb_writebatch_singledelete_cf(batch->native, family->native, key ? key : "", length);
    else rocksdb_writebatch_singledelete(batch->native, key ? key : "", length);
    return batch_appended(batch, family, before, BATCH_SINGLE);
}

int xl_rocksdb_batch_put_at(void *handle, void *column, const char *key, size_t length,
                              const char *timestamp, size_t width, const char *value, size_t size)
{
    XlRocksBatch *batch = handle;
    XlRocksFamily *family = column;
    if (!family || !batch_accepts(batch, family)) return 0;
    int before = rocksdb_writebatch_count(batch->native);
    rocksdb_writebatch_put_cf_with_ts(batch->native, family->native, key ? key : "", length,
                                     timestamp ? timestamp : "", width, value ? value : "", size);
    return batch_appended(batch, family, before, 0);
}

int xl_rocksdb_batch_delete_at(void *handle, void *column, const char *key, size_t length,
                              const char *timestamp, size_t width)
{
    XlRocksBatch *batch = handle;
    XlRocksFamily *family = column;
    if (!family || !batch_accepts(batch, family)) return 0;
    int before = rocksdb_writebatch_count(batch->native);
    rocksdb_writebatch_delete_cf_with_ts(batch->native, family->native, key ? key : "", length,
                                     timestamp ? timestamp : "", width);
    return batch_appended(batch, family, before, 0);
}

int xl_rocksdb_batch_singledelete_at(void *handle, void *column, const char *key, size_t length,
                              const char *timestamp, size_t width)
{
    XlRocksBatch *batch = handle;
    XlRocksFamily *family = column;
    if (!family || !batch_accepts(batch, family)) return 0;
    int before = rocksdb_writebatch_count(batch->native);
    rocksdb_writebatch_singledelete_cf_with_ts(batch->native, family->native, key ? key : "", length,
                                     timestamp ? timestamp : "", width);
    return batch_appended(batch, family, before, BATCH_SINGLE);
}

int xl_rocksdb_batch_putv(void *handle, void *column, const XlRocksKey *keys, int nkeys,
                          const XlRocksKey *values, int nvalues)
{
    XlRocksBatch *batch = handle;
    XlRocksFamily *family = column;
    if (!batch_accepts(batch, family)) return 0;
    XlRocksParts key, value;
    if (!indexed_parts(&key, keys, nkeys)) return -2;
    if (!indexed_parts(&value, values, nvalues)) {
        free(key.data);
        return -2;
    }
    int before = rocksdb_writebatch_count(batch->native);
    if (family)
        rocksdb_writebatch_putv_cf(batch->native, family->native, nkeys, key.data, key.sizes, nvalues, value.data, value.sizes);
    else
        rocksdb_writebatch_putv(batch->native, nkeys, key.data, key.sizes, nvalues, value.data, value.sizes);
    free(key.data);
    free(value.data);
    return batch_appended(batch, family, before, 0);
}

int xl_rocksdb_batch_mergev(void *handle, void *column, const XlRocksKey *keys, int nkeys,
                          const XlRocksKey *values, int nvalues)
{
    XlRocksBatch *batch = handle;
    XlRocksFamily *family = column;
    if (!batch_accepts(batch, family)) return 0;
    XlRocksParts key, value;
    if (!indexed_parts(&key, keys, nkeys)) return -2;
    if (!indexed_parts(&value, values, nvalues)) {
        free(key.data);
        return -2;
    }
    int before = rocksdb_writebatch_count(batch->native);
    if (family)
        rocksdb_writebatch_mergev_cf(batch->native, family->native, nkeys, key.data, key.sizes, nvalues, value.data, value.sizes);
    else
        rocksdb_writebatch_mergev(batch->native, nkeys, key.data, key.sizes, nvalues, value.data, value.sizes);
    free(key.data);
    free(value.data);
    return batch_appended(batch, family, before, BATCH_COLUMN);
}

int xl_rocksdb_batch_deletev(void *handle, void *column, const XlRocksKey *keys, int nkeys)
{
    XlRocksBatch *batch = handle;
    XlRocksFamily *family = column;
    if (!batch_accepts(batch, family)) return 0;
    XlRocksParts key;
    if (!indexed_parts(&key, keys, nkeys)) return -2;
    int before = rocksdb_writebatch_count(batch->native);
    if (family)
        rocksdb_writebatch_deletev_cf(batch->native, family->native, nkeys, key.data, key.sizes);
    else
        rocksdb_writebatch_deletev(batch->native, nkeys, key.data, key.sizes);
    free(key.data);
    return batch_appended(batch, family, before, 0);
}

int xl_rocksdb_batch_delete_rangev(void *handle, void *column, const XlRocksKey *keys, int nkeys,
                          const XlRocksKey *values, int nvalues)
{
    XlRocksBatch *batch = handle;
    XlRocksFamily *family = column;
    if (!batch_accepts(batch, family)) return 0;
    if (nkeys != nvalues) return -1;
    XlRocksParts key, value;
    if (!indexed_parts(&key, keys, nkeys)) return -2;
    if (!indexed_parts(&value, values, nvalues)) {
        free(key.data);
        return -2;
    }
    int before = rocksdb_writebatch_count(batch->native);
    if (family)
        rocksdb_writebatch_delete_rangev_cf(batch->native, family->native, nkeys, key.data, key.sizes, value.data, value.sizes);
    else
        rocksdb_writebatch_delete_rangev(batch->native, nkeys, key.data, key.sizes, value.data, value.sizes);
    free(key.data);
    free(value.data);
    return batch_appended(batch, family, before, BATCH_RANGE);
}

static void batch_visit_put(void *state, uint32_t id, const char *k, size_t kn, const char *v, size_t vn)
{
    IndexedVisit *visit = state;
    if (!visit->status) visit->status = visit->visitor(visit->context, k, kn, v, vn, INDEX_PUT, id);
}

static void batch_visit_remove(void *state, uint32_t id, const char *k, size_t kn)
{
    IndexedVisit *visit = state;
    if (!visit->status) visit->status = visit->visitor(visit->context, k, kn, "", 0, INDEX_DELETE, id);
}

static void batch_visit_merge(void *state, uint32_t id, const char *k, size_t kn, const char *v, size_t vn)
{
    IndexedVisit *visit = state;
    if (!visit->status) visit->status = visit->visitor(visit->context, k, kn, v, vn, INDEX_MERGE, id);
}

#ifdef _WIN32
static void batch_visit_log(void *state, const char *data, size_t size)
{
    IndexedVisit *visit = state;
    if (!visit->status) visit->status = visit->visitor(visit->context, "", 0, data, size, INDEX_LOG, 0);
}
#endif

int xl_rocksdb_batch_visit(void *handle, XlRocksIndexVisitor visitor, void *context)
{
    XlRocksBatch *batch = handle;
    IndexedVisit state = {visitor, context, 0};
    /* Preserve kinds omitted by the SDK C handlers and the original log
     * ordering on the 9.11 SDK, which lacks the two log-aware iterators. */
    unsigned decode = BATCH_RANGE | BATCH_SINGLE;
#ifndef _WIN32
    decode |= BATCH_LOG;
#endif
    if (batch->flags & decode) {
        IndexedReader reader;
        IndexedRecord r;
        size_t length;
        const char *data = rocksdb_writebatch_data(batch->native, &length);
        if (!indexed_reader(&reader, data, length)) return -1;
        int status;
        while ((status = read_batch_record(&reader, &r, 1)) > 0) {
            int result = visitor(context, r.key.data, r.key.length, r.value.data, r.value.length, r.kind, r.column);
            if (result) return result;
        }
        return status;
    }
#ifdef _WIN32
    if (batch->flags & BATCH_LOG) {
        if (batch->flags & BATCH_COLUMN)
            rocksdb_writebatch_iterate_cf_ld(batch->native, &state, batch_visit_put, batch_visit_remove,
                                             batch_visit_merge, batch_visit_log);
        else
            rocksdb_writebatch_iterate_ld(batch->native, &state, indexed_visit_put, indexed_visit_delete, batch_visit_log);
        return state.status;
    }
#endif
    if (batch->flags & BATCH_COLUMN)
        rocksdb_writebatch_iterate_cf(batch->native, &state, batch_visit_put, batch_visit_remove, batch_visit_merge);
    else
        rocksdb_writebatch_iterate(batch->native, &state, indexed_visit_put, indexed_visit_delete);
    return state.status;
}

int xl_rocksdb_batch_timestamps(void *handle, const int *widths, int count,
                               const char *stamp, size_t size, void **failure)
{
    XlRocksBatch *batch = handle;
    *failure = NULL;
    size_t length;
    const char *data = rocksdb_writebatch_data(batch->native, &length);
    IndexedReader reader;
    IndexedRecord r;
    if (!stamp || !size || !indexed_reader(&reader, data, length)) return 0;
    int index = 0, status, range_seen = 0;
    while ((status = read_batch_record(&reader, &r, 1)) > 0) {
        if (r.kind == INDEX_LOG) continue;
        if (r.kind == BATCH_RANGE_TAG) range_seen = 1;
        int endpoints = r.kind == BATCH_RANGE_TAG ? 2 : 1;
        for (int i = 0; i < endpoints; ++i) {
            if (index >= count || !widths) return 0;
            int width = widths[index++];
            if (width == 0) continue;
            if ((size_t)width != size || size > (i ? r.value.length : r.key.length)) return 0;
            /* In both pinned SDKs TimestampUpdater advances its protection
             * index per endpoint, while DeleteRange stores only one checksum. */
            if (batch->protected_keys && range_seen) return -1;
        }
    }
    if (status || index != count) return 0;
    IndexedWidths plan = {widths, count};
    char *error = NULL;
    rocksdb_writebatch_update_timestamps(batch->native, stamp, size, &plan, indexed_width, &error);
    *failure = error;
    return 1;
}
