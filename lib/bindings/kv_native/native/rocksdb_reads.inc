#include "../include/rocksdb_reads_abi.h"

typedef struct {
    XlKvDatabase *db;
    rocksdb_pinnableslice_t *slice;
#ifdef _WIN32
    rocksdb_pinnable_handle_t *handle;
#endif
} XlRocksPin;

static void adopt_pin(XlKvDatabase *db, rocksdb_pinnableslice_t *slice, char *err,
                      void **out, void **failure)
{
    *out = NULL;
    *failure = rocks_io_status(err);
    if (!slice) return;
    XlRocksPin *pin = *failure ? NULL : malloc(sizeof(*pin));
    if (!pin) {
        rocksdb_pinnableslice_destroy(slice);
        if (!*failure) *failure = &rocks_no_memory;
        return;
    }
    retain_rocks_database(db);
    *pin = (XlRocksPin){.db = db, .slice = slice};
    *out = pin;
}

static rocksdb_pinnableslice_t *rocks_read_slice(XlKvDatabase *db, XlRocksFamily *family,
                                                const rocksdb_readoptions_t *options,
                                                const char *key, size_t length, char **err)
{
    if (!key) key = "";
    if (db->transaction_db)
        return family
            ? rocksdb_transactiondb_get_pinned_cf(db->transaction_db, options, family->native, key, length, err)
            : rocksdb_transactiondb_get_pinned(db->transaction_db, options, key, length, err);
    return family
        ? rocksdb_get_pinned_cf(db->database, options, family->native, key, length, err)
        : rocksdb_get_pinned(db->database, options, key, length, err);
}

static void rocks_get_pinned(XlKvDatabase *db, XlRocksFamily *family, const rocksdb_readoptions_t *options,
                             const char *key, size_t length, void **out, void **failure)
{
    char *err = NULL;
    rocksdb_pinnableslice_t *slice = rocks_read_slice(db, family, options, key, length, &err);
    adopt_pin(db, slice, err, out, failure);
}

void xl_rocksdb_get_pinned(void *database, void *column, const char *key, size_t length,
                           void **out, void **failure)
{
    XlKvDatabase *db = database;
#ifdef _WIN32
    /* Only 11.1.1 has v2 handles. Keep the original slice API for explicit
     * read options, transactions, indexed batches and the 9.11.2 build. */
    if (!db->transaction_db) {
        XlRocksFamily *family = column;
        char *err = NULL;
        if (!key) key = "";
        rocksdb_pinnable_handle_t *value = family
            ? rocksdb_get_pinned_cf_v2(db->database, db->read_options, family->native, key, length, &err)
            : rocksdb_get_pinned_v2(db->database, db->read_options, key, length, &err);
        *failure = rocks_io_status(err);
        *out = NULL;
        if (!value) return;
        XlRocksPin *pin = *failure ? NULL : malloc(sizeof(*pin));
        if (!pin) {
            rocksdb_pinnable_handle_destroy(value);
            if (!*failure) *failure = &rocks_no_memory;
            return;
        }
        retain_rocks_database(db);
        *pin = (XlRocksPin){.db = db, .handle = value};
        *out = pin;
        return;
    }
#endif
    rocks_get_pinned(db, column, db->read_options, key, length, out, failure);
}

void xl_rocksdb_txn_get_pinned(void *handle, void *column, int snapshot, int for_update, int exclusive,
                               const char *key, size_t length, void **out, void **failure)
{
    XlRocksTransaction *txn = handle;
    XlRocksFamily *family = column;
    const rocksdb_readoptions_t *read = snapshot ? txn->snapshot_read : txn->db->read_options;
    char *err = NULL;
    rocksdb_pinnableslice_t *slice;
    if (!key) key = "";
    if (for_update)
        slice = family
            ? rocksdb_transaction_get_pinned_for_update_cf(txn->native, read, family->native, key, length, exclusive != 0, &err)
            : rocksdb_transaction_get_pinned_for_update(txn->native, read, key, length, exclusive != 0, &err);
    else
        slice = family
            ? rocksdb_transaction_get_pinned_cf(txn->native, read, family->native, key, length, &err)
            : rocksdb_transaction_get_pinned(txn->native, read, key, length, &err);
    adopt_pin(txn->db, slice, err, out, failure);
}

void xl_rocksdb_pin_close(void *handle)
{
    XlRocksPin *pin = handle;
    if (!pin) return;
#ifdef _WIN32
    if (pin->handle) rocksdb_pinnable_handle_destroy(pin->handle);
#endif
    if (pin->slice) rocksdb_pinnableslice_destroy(pin->slice);
    xl_rocksdb_close(pin->db);
    free(pin);
}

static const char *pin_data(XlRocksPin *pin, size_t *size)
{
#ifdef _WIN32
    if (pin->handle) return rocksdb_pinnable_handle_get_value(pin->handle, size);
#endif
    return rocksdb_pinnableslice_value(pin->slice, size);
}

uint64_t xl_rocksdb_pin_size(void *handle)
{
    size_t size;
    pin_data(handle, &size);
    return size;
}

void xl_rocksdb_pin_value(void *handle, xbytesview *out)
{
    size_t size;
    const char *data = pin_data(handle, &size);
    *out = (xbytesview){(const unsigned char *)(size ? data : ""), size};
}

typedef struct {
    size_t capacity;
    size_t size;
    unsigned char found, copied;
    char data[];
} XlRocksBuffer;

void *xl_rocksdb_buffer_new(size_t capacity)
{
    if (capacity > INT32_MAX || capacity > SIZE_MAX - sizeof(XlRocksBuffer)) return NULL;
    /* Even an empty value can reach memcpy in the 11.1.1 C adapter. */
    XlRocksBuffer *buffer = malloc(sizeof(*buffer) + (capacity ? capacity : 1));
    if (buffer) *buffer = (XlRocksBuffer){.capacity = capacity};
    return buffer;
}

void xl_rocksdb_buffer_close(void *handle)
{
    free(handle);
}

int xl_rocksdb_buffer_state(void *handle)
{
    XlRocksBuffer *buffer = handle;
    return buffer->copied ? 2 : buffer->found ? 1 : 0;
}

uint64_t xl_rocksdb_buffer_size(void *handle)
{
    return ((XlRocksBuffer *)handle)->size;
}

void xl_rocksdb_buffer_value(void *handle, xbytesview *out)
{
    XlRocksBuffer *buffer = handle;
    *out = (xbytesview){(const unsigned char *)buffer->data, buffer->copied ? buffer->size : 0};
}

static void *rocks_buffer_read(XlKvDatabase *db, XlRocksFamily *family, const rocksdb_readoptions_t *options,
                               XlRocksBuffer *buffer, const char *key, size_t length)
{
    char *err = NULL;
    buffer->size = 0;
    buffer->found = buffer->copied = 0;
    if (!key) key = "";
#ifdef _WIN32
    if (!db->transaction_db) {
        buffer->copied = family
            ? rocksdb_get_into_buffer_cf(db->database, options, family->native, key, length,
                                         buffer->data, buffer->capacity, &buffer->size, &buffer->found, &err)
            : rocksdb_get_into_buffer(db->database, options, key, length,
                                      buffer->data, buffer->capacity, &buffer->size, &buffer->found, &err);
        return rocks_io_status(err);
    }
#endif
    /* 9.11.2 and TransactionDB expose slices. Copy only complete values. */
    rocksdb_pinnableslice_t *slice = rocks_read_slice(db, family, options, key, length, &err);
    if (slice) {
        if (!err) {
            buffer->found = 1;
            const char *data = rocksdb_pinnableslice_value(slice, &buffer->size);
            if (buffer->size <= buffer->capacity) {
                if (buffer->size) memcpy(buffer->data, data, buffer->size);
                buffer->copied = 1;
            }
        }
        rocksdb_pinnableslice_destroy(slice);
    }
    return rocks_io_status(err);
}

typedef struct {
    size_t count;
    const char **keys;
    size_t *lengths;
    char **values;
    size_t *sizes;
    char **errors;
    char **timestamps;
    size_t *widths;
    const rocksdb_column_family_handle_t **families;
} XlRocksMulti;

static XlRocksMulti *rocks_multi_create(size_t count, int with_columns, int timestamps)
{
    /* The C API takes parallel arrays. Allocate all of them together. */
    size_t slot = 3 * sizeof(char *) + 2 * sizeof(size_t) +
                  (timestamps ? sizeof(char *) + sizeof(size_t) : 0) +
                  (with_columns ? sizeof(rocksdb_column_family_handle_t *) : 0);
    if (!count || count > (SIZE_MAX - sizeof(XlRocksMulti)) / slot) return NULL;
    XlRocksMulti *m = calloc(1, sizeof(*m) + count * slot);
    if (!m) return NULL;
    m->count = count;
    m->keys = (void *)(m + 1);
    m->values = (void *)(m->keys + count);
    m->errors = m->values + count;
    m->lengths = (void *)(m->errors + count);
    m->sizes = m->lengths + count;
    void *next = m->sizes + count;
    if (timestamps) {
        m->timestamps = next;
        m->widths = (void *)(m->timestamps + count);
        next = m->widths + count;
    }
    if (with_columns) m->families = next;
    return m;
}

void *xl_rocksdb_multi_create(size_t count, int with_columns)
{
    return rocks_multi_create(count, with_columns, 0);
}

void *xl_rocksdb_multi_create_at(size_t count, int with_columns)
{
    return rocks_multi_create(count, with_columns, 1);
}

void xl_rocksdb_multi_family(void *handle, size_t index, void *column)
{
    XlRocksMulti *m = handle;
    m->families[index] = ((XlRocksFamily *)column)->native;
}

void xl_rocksdb_multi_close(void *handle)
{
    XlRocksMulti *m = handle;
    if (!m) return;
    for (size_t i = 0; i < m->count; ++i) {
        if (m->values[i]) rocksdb_free(m->values[i]);
        if (m->timestamps && m->timestamps[i]) rocksdb_free(m->timestamps[i]);
        if (m->errors[i]) rocksdb_free(m->errors[i]);
    }
    free(m);
}

static int rocks_multi_keys(XlRocksMulti *m, const XlRocksKey *keys, size_t count)
{
    if (m->count != count) return 0;
    for (size_t i = 0; i < count; ++i) {
        m->keys[i] = keys[i].data ? keys[i].data : "";
        m->lengths[i] = keys[i].length;
        if (m->families && !m->families[i]) return 0;
    }
    return 1;
}

int xl_rocksdb_multi_get_at(void *handle, void *database, void *view, const XlRocksKey *keys,
                            size_t count, const char *ts, size_t width)
{
    XlRocksMulti *m = handle;
    XlKvDatabase *db = database;
    XlRocksSnapshot *snapshot = view;
    if (!m->timestamps || !rocks_multi_keys(m, keys, count)) return 0;
    rocksdb_readoptions_t *options = rocksdb_readoptions_create();
    if (!options) return -1;
    if (snapshot) rocksdb_readoptions_set_snapshot(options, snapshot->native);
    rocksdb_readoptions_set_timestamp(options, ts, width);
    if (m->families)
        rocksdb_multi_get_cf_with_ts(db->database, options, m->families, count, m->keys, m->lengths,
            m->values, m->sizes, m->timestamps, m->widths, m->errors);
    else
        rocksdb_multi_get_with_ts(db->database, options, count, m->keys, m->lengths, m->values,
            m->sizes, m->timestamps, m->widths, m->errors);
    rocksdb_readoptions_destroy(options);
    return 1;
}

void xl_rocksdb_multi_take_timestamp(void *handle, size_t index, void **data, size_t *width)
{
    XlRocksMulti *m = handle;
    *data = m->timestamps[index];
    *width = m->widths[index];
    m->timestamps[index] = NULL;
}

static int rocks_multi_read(XlRocksMulti *m, XlKvDatabase *db, XlRocksTransaction *txn,
                            const rocksdb_readoptions_t *read, int for_update,
                            const XlRocksKey *keys, size_t count)
{
    if (!rocks_multi_keys(m, keys, count)) return 0;
    if (txn && for_update) {
        if (m->families)
            rocksdb_transaction_multi_get_for_update_cf(txn->native, read, m->families, count,
                m->keys, m->lengths, m->values, m->sizes, m->errors);
        else
            rocksdb_transaction_multi_get_for_update(txn->native, read, count, m->keys, m->lengths,
                m->values, m->sizes, m->errors);
    } else if (txn) {
        if (m->families)
            rocksdb_transaction_multi_get_cf(txn->native, read, m->families, count,
                m->keys, m->lengths, m->values, m->sizes, m->errors);
        else
            rocksdb_transaction_multi_get(txn->native, read, count, m->keys, m->lengths,
                m->values, m->sizes, m->errors);
    } else if (db->transaction_db) {
        if (m->families)
            rocksdb_transactiondb_multi_get_cf(db->transaction_db, read, m->families, count,
                m->keys, m->lengths, m->values, m->sizes, m->errors);
        else
            rocksdb_transactiondb_multi_get(db->transaction_db, read, count, m->keys, m->lengths,
                m->values, m->sizes, m->errors);
    } else {
        if (m->families)
            rocksdb_multi_get_cf(db->database, read, m->families, count, m->keys, m->lengths,
                m->values, m->sizes, m->errors);
        else
            rocksdb_multi_get(db->database, read, count, m->keys, m->lengths,
                m->values, m->sizes, m->errors);
    }
    return 1;
}

int xl_rocksdb_multi_get(void *handle, void *database, void *transaction, int snapshot, int for_update,
                         const XlRocksKey *keys, size_t count)
{
    XlKvDatabase *db = database;
    XlRocksTransaction *txn = transaction;
    return rocks_multi_read(handle, db, txn, snapshot ? txn->snapshot_read : db->read_options,
                            for_update, keys, count);
}

void *xl_rocksdb_multi_error(void *handle, size_t index)
{
    return ((XlRocksMulti *)handle)->errors[index];
}

void xl_rocksdb_multi_take(void *handle, size_t index, void **data, size_t *size)
{
    XlRocksMulti *m = handle;
    *data = m->values[index];
    *size = m->sizes[index];
    m->values[index] = NULL;
}
