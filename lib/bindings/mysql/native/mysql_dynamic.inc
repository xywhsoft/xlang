/* Connector/C 3.4.11 on Windows exports the dynamic column API. The
 * pinned Linux build has none of these symbols. Keep its bridge loadable. */
#if defined(_WIN32) && !defined(XL_MYSQL_NO_DYNCOL)
#include <ma_config.h>
typedef unsigned int uint;
#include <mariadb_dyncol.h>
#include <math.h>

_Static_assert(sizeof(longlong) == sizeof(int64_t), "Connector/C longlong ABI");

typedef struct {
    DYNAMIC_COLUMN packed;
    MYSQL_LEX_STRING *keys;
    unsigned *numbers;
    DYNAMIC_COLUMN_VALUE *values;
    unsigned count, capacity;
    size_t names, bytes;
    int named, foreign, copied, json_compatible;
} MysqlDyn;

/* Connector/C allocates unpack/list arrays in its own CRT. The SDK
 * releases a dynamic string by freeing its str buffer in that same CRT. */
static void dyn_release(void *buffer)
{
    if (!buffer) return;
    DYNAMIC_COLUMN owner = {.str = buffer};
    mariadb_dyncol_free(&owner);
}

static char *dyn_copy(const char *data, size_t size)
{
    if ((!data && size) || size == SIZE_MAX) return NULL;
    char *copy = malloc(size + 1);
    if (!copy) return NULL;
    if (size) memcpy(copy, data, size);
    copy[size] = 0;
    return copy;
}

static size_t dyn_uint(const unsigned char *p, unsigned width)
{
    size_t value = 0;
    while (width) value = (value << 8) | p[--width];
    return value;
}

/* Inspect the directory before asking Connector/C to decode values.
 * Its check() rejects equal offsets, even though integer zero occupies
 * zero bytes. Keep checkStatus() exact and allow that one layout here.
 * The client format uses 3 type bits for numbers and 4 for names. */
static int dyn_inspect(DYNAMIC_COLUMN *input, unsigned depth, int *json)
{
    const unsigned char *p = (const unsigned char *)input->str;
    size_t length = input->length;
    if (depth > 8 || length > INT_MAX / 4) return ER_DYNCOL_LIMIT;
    if (!length) return depth ? ER_DYNCOL_FORMAT : 0;
    if (!p || length < 3 || (p[0] & ~7)) return ER_DYNCOL_FORMAT;
    int named = !!(p[0] & 4);
    unsigned fixed = named ? 5 : 3, bits = named ? 4 : 3, width = (p[0] & 3) + 1 + named;
    if (length < fixed) return ER_DYNCOL_FORMAT;
    size_t count = dyn_uint(p + 1, 2), pool = named ? dyn_uint(p + 3, 2) : 0;
    size_t start = fixed + (width + 2) * count + pool;
    if (start > length || (!count && (pool || start != length))) return ER_DYNCOL_FORMAT;
    const unsigned char *names = p + start - pool, *data = p + start;
    int zero = 0;
    MYSQL_LEX_STRING previous = {0};
    for (size_t i = 0; i < count; ++i) {
        const unsigned char *entry = p + fixed + i * (width + 2);
        size_t key = dyn_uint(entry, 2);
        if (named) {
            size_t end = i + 1 == count ? pool : dyn_uint(entry + width + 2, 2);
            if ((!i && key) || key > end || end > pool || end - key > MAX_NAME_LENGTH)
                return ER_DYNCOL_FORMAT;
            MYSQL_LEX_STRING current = {(char *)names + key, end - key};
            if (i && mariadb_dyncol_column_cmp_named(&previous, &current) >= 0) return ER_DYNCOL_FORMAT;
            previous = current;
        } else if (i && key <= dyn_uint(entry - (width + 2), 2)) return ER_DYNCOL_FORMAT;
        size_t encoded = dyn_uint(entry + 2, width);
        unsigned type = (encoded & ((1u << bits) - 1)) + 1;
        size_t offset = encoded >> bits;
        size_t end = i + 1 == count ? length - start : dyn_uint(entry + width + 4, width) >> bits;
        if ((!i && offset) || offset > end || end > length - start ||
            offset == (((size_t)1 << (width * 8 - bits)) - 1)) return ER_DYNCOL_FORMAT;
        size_t size = end - offset;
        switch (type) {
        case DYN_COL_INT: case DYN_COL_UINT:
            if (size > 8) return ER_DYNCOL_FORMAT;
            if (!size && i + 1 < count) zero = 1;
            break;
        case DYN_COL_DOUBLE:
            if (size != 8) return ER_DYNCOL_FORMAT;
            break;
        case DYN_COL_DATETIME:
            if (size != 6 && size != 9) return ER_DYNCOL_FORMAT;
            break;
        case DYN_COL_DATE:
            if (size != 3) return ER_DYNCOL_FORMAT;
            break;
        case DYN_COL_TIME:
            if (size != 3 && size != 6) return ER_DYNCOL_FORMAT;
            break;
        case DYN_COL_STRING: {
            size_t n = 0;
            while (n < size && n < 5 && (data[offset+n] & 128)) ++n;
            if (n >= size || n == 5 || (n == 4 && data[offset+n] > 15)) return ER_DYNCOL_FORMAT;
            if (data[offset] != 33) *json = 0;
            break;
        }
        case DYN_COL_DYNCOL: {
            DYNAMIC_COLUMN nested = {.str = (char *)data + offset, .length = size};
            int rc = dyn_inspect(&nested, depth + 1, json);
            if (rc) return rc;
            break;
        }
        default: return ER_DYNCOL_FORMAT;
        }
    }
    if (!zero) return mariadb_dyncol_check(input);
    /* Still decode every value, including its collation, in a layout
     * where the connector's check would stop at a zero-width integer. */
    MYSQL_LEX_STRING *keys = NULL;
    DYNAMIC_COLUMN_VALUE *values = NULL;
    unsigned decoded = 0;
    int rc = mariadb_dyncol_unpack(input, &decoded, &keys, &values);
    dyn_release(keys);
    dyn_release(values);
    return rc ? rc : decoded == count ? 0 : ER_DYNCOL_FORMAT;
}

static void dyn_clear(MysqlDyn *d)
{
    if (d->copied) free(d->packed.str);
    else mariadb_dyncol_free(&d->packed);
    d->copied = 0;
    mariadb_dyncol_init(&d->packed);
}

API int xl_mysql_dyn_restore(void *handle, const char *data, size_t size)
{
    MysqlDyn *d = handle;
    DYNAMIC_COLUMN input = {.str = (char *)data, .length = size};
    int json = 1;
    int rc = dyn_inspect(&input, 0, &json);
    if (rc) return rc;
    char *copy = dyn_copy(data, size);
    if (!copy) return ER_DYNCOL_RESOURCE;
    dyn_clear(d);
    d->packed.str = copy;
    d->packed.length = size;
    d->copied = 1;
    d->json_compatible = json;
    if (size) d->named = mariadb_dyncol_has_names(&d->packed);
    return 0;
}

API int xl_mysql_dyn_available(void)
{
    return 1;
}

API void xl_mysql_dyn_close(void *handle)
{
    MysqlDyn *d = handle;
    if (!d) return;
    if (d->foreign) {
        dyn_release(d->keys);
        dyn_release(d->numbers);
        dyn_release(d->values);
    } else {
        for (unsigned i = 0; i < d->count; ++i) {
            if (d->keys) free(d->keys[i].str);
            DYNAMIC_COLUMN_VALUE *v = d->values + i;
            if (v->type == DYN_COL_STRING || v->type == DYN_COL_DYNCOL) free(v->x.string.value.str);
        }
        free(d->keys);
        free(d->numbers);
        free(d->values);
    }
    dyn_clear(d);
    free(d);
}

API void *xl_mysql_dyn_new(int named, unsigned slots)
{
    if (slots > UINT16_MAX || ensure_library()) return NULL;
    MysqlDyn *d = calloc(1, sizeof(*d));
    if (!d) return NULL;
    d->named = !!named;
    d->json_compatible = 1;
    d->capacity = slots;
    if (slots) {
        if (named) d->keys = calloc(slots, sizeof(*d->keys));
        else d->numbers = calloc(slots, sizeof(*d->numbers));
        d->values = calloc(slots, sizeof(*d->values));
        if (!d->values || (!d->keys && !d->numbers)) {
            xl_mysql_dyn_close(d);
            return NULL;
        }
    }
    return d;
}

static int dyn_time(DYNAMIC_COLUMN_VALUE *v, int date, int time, int micros, int negative)
{
    MYSQL_TIME *t = &v->x.time_value;
    if (date < 0 || date > 99991231 || time < 0 || time > 8385959 || micros < 0 || micros >= 1000000 ||
        (v->type == DYN_COL_DATE && (time || micros)) || (v->type == DYN_COL_TIME && date) ||
        (v->type != DYN_COL_TIME && (time > 235959 || negative))) return ER_DYNCOL_DATA;
    t->year = date / 10000;
    t->month = date / 100 % 100;
    t->day = date % 100;
    t->hour = time / 10000;
    t->minute = time / 100 % 100;
    t->second = time % 100;
    t->second_part = micros;
    t->neg = !!negative;
    t->time_type = v->type == DYN_COL_TIME ? MYSQL_TIMESTAMP_TIME :
                   v->type == DYN_COL_DATE ? MYSQL_TIMESTAMP_DATE : MYSQL_TIMESTAMP_DATETIME;
    if (t->minute > 59 || t->second > 59 || t->month > 12 || t->day > 31) return ER_DYNCOL_DATA;
    return 0;
}

/* Each batch owns its inputs, including a snapshot of every child. No
 * borrowed xlang buffer survives the call to set(). */
API int xl_mysql_dyn_set(void *handle, int number, const char *key, size_t size, int type,
                         int64_t integer, uint64_t positive, double real, const char *data, size_t length,
                         unsigned charset, int date, int time, int micros, int negative, void *child)
{
    MysqlDyn *d = handle, *nested = child;
    if (!d || d->count >= d->capacity || (d->named ? number != -1 : (number < 0 || number > UINT16_MAX)) ||
        (!key && size) || (!data && length)) return ER_DYNCOL_DATA;
    if (size > MAX_NAME_LENGTH || size + d->names > MAX_TOTAL_NAME_LENGTH) return ER_DYNCOL_LIMIT;
    unsigned i = d->count;
    DYNAMIC_COLUMN_VALUE v = {0};
    v.type = type;
    switch (type) {
    case DYN_COL_NULL: break;
    case DYN_COL_INT: v.x.long_value = integer; break;
    case DYN_COL_UINT: v.x.ulong_value = positive; break;
    case DYN_COL_DOUBLE: v.x.double_value = real; break;
    case DYN_COL_DATE: case DYN_COL_DATETIME: case DYN_COL_TIME:
        if (dyn_time(&v, date, time, micros, negative)) return ER_DYNCOL_DATA;
        break;
    case DYN_COL_DYNCOL:
        if (!d->named) return ER_DYNCOL_DATA;
        if (nested) {
            data = nested->packed.str;
            length = nested->packed.length;
        } else {
            DYNAMIC_COLUMN raw = {.str = (char *)data, .length = length};
            int json = 1;
            int rc = dyn_inspect(&raw, 1, &json);
            if (rc) return rc;
        }
        if (!length) return ER_DYNCOL_DATA;
        break;
    case DYN_COL_STRING:
        v.x.string.charset = mariadb_get_charset_by_nr(charset);
        if (!v.x.string.charset || v.x.string.charset->nr != charset) return ER_DYNCOL_UNKNOWN_CHARSET;
        break;
    default: return ER_DYNCOL_DATA; /* No client-side DECIMAL representation. */
    }
    if (length > INT_MAX / 4 || d->bytes > INT_MAX / 4 - length) return ER_DYNCOL_LIMIT;
    if (d->named) {
        d->keys[i].str = dyn_copy(key, size);
        if (!d->keys[i].str) return ER_DYNCOL_RESOURCE;
        d->keys[i].length = size;
    } else d->numbers[i] = number;
    if (type == DYN_COL_STRING || type == DYN_COL_DYNCOL) {
        v.x.string.value.str = dyn_copy(data, length);
        if (!v.x.string.value.str) {
            if (d->keys) free(d->keys[i].str);
            return ER_DYNCOL_RESOURCE;
        }
        v.x.string.value.length = length;
    }
    d->values[i] = v;
    ++d->count;
    d->bytes += length;
    d->names += size;
    return 0;
}

API int xl_mysql_dyn_named(void *handle)
{
    MysqlDyn *d = handle;
    return d->packed.length ? mariadb_dyncol_has_names(&d->packed) : d->named;
}

API int xl_mysql_dyn_check(void *handle)
{
    return mariadb_dyncol_check(&((MysqlDyn *)handle)->packed);
}

API int xl_mysql_dyn_count(void *handle)
{
    unsigned count = 0;
    int rc = mariadb_dyncol_column_count(&((MysqlDyn *)handle)->packed, &count);
    return rc ? rc : (int)count;
}

API int xl_mysql_dyn_compare(const char *a, size_t alen, const char *b, size_t blen)
{
    MYSQL_LEX_STRING x = {(char *)(a ? a : ""), alen}, y = {(char *)(b ? b : ""), blen};
    int c = mariadb_dyncol_column_cmp_named(&x, &y);
    return (c > 0) - (c < 0);
}

/* Unpack borrows the stored bytes. A list lives only inside the synchronous
 * copy loop or during creation of a scratch column for an update. */
API int xl_mysql_dyn_list(void *handle, int mode, void **result)
{
    MysqlDyn *d = handle;
    *result = NULL;
    MysqlDyn *list = xl_mysql_dyn_new(d->named, 0);
    if (!list) return ER_DYNCOL_RESOURCE;
    list->foreign = 1;
    int rc;
    if (mode == 1) rc = mariadb_dyncol_list_named(&d->packed, &list->count, &list->keys);
    else if (mode == 2) rc = mariadb_dyncol_list_num(&d->packed, &list->count, &list->numbers);
    else {
        rc = mariadb_dyncol_unpack(&d->packed, &list->count, &list->keys, &list->values);
        if (!rc && !d->named) {
            unsigned count = 0;
            rc = mariadb_dyncol_list_num(&d->packed, &count, &list->numbers);
            if (!rc && count != list->count) rc = ER_DYNCOL_FORMAT;
        }
    }
    if (rc) {
        xl_mysql_dyn_close(list);
        return rc;
    }
    *result = list;
    return (int)list->count;
}

static int dyn_pack(DYNAMIC_COLUMN *out, MysqlDyn *batch)
{
    if (!batch->count) return 0;
    return batch->named ?
        mariadb_dyncol_create_many_named(out, batch->count, batch->keys, batch->values, 1) :
        mariadb_dyncol_create_many_num(out, batch->count, batch->numbers, batch->values, 1);
}

/* Never let update_many mutate the live value on failure. Repack with
 * the SDK first so its realloc always sees memory from its own allocator. */
API int xl_mysql_dyn_apply(void *handle, void *edits, int replace)
{
    MysqlDyn *d = handle, *batch = edits;
    DYNAMIC_COLUMN next = {0};
    if (!d || !batch || d == batch || d->named != batch->named || batch->capacity != batch->count)
        return ER_DYNCOL_DATA;
    if (!replace && !batch->count) return 0;
    int rc;
    int keep = !replace && d->packed.length;
    if (!keep) rc = dyn_pack(&next, batch);
    else {
        void *old = NULL;
        rc = xl_mysql_dyn_list(d, 0, &old);
        if (rc < 0) return rc;
        MysqlDyn *items = old;
        size_t names = batch->names;
        if (d->named) {
            for (unsigned i = 0; i < items->count; ++i) names += items->keys[i].length;
        }
        if (names > MAX_TOTAL_NAME_LENGTH || items->count + batch->count > UINT16_MAX ||
            d->packed.length + batch->bytes > INT_MAX / 4) rc = ER_DYNCOL_LIMIT;
        else rc = dyn_pack(&next, items);
        xl_mysql_dyn_close(items);
        if (!rc && !next.length) rc = dyn_pack(&next, batch);
        else if (!rc && d->named)
            rc = mariadb_dyncol_update_many_named(&next, batch->count, batch->keys, batch->values);
        else if (!rc)
            rc = mariadb_dyncol_update_many_num(&next, batch->count, batch->numbers, batch->values);
    }
    int json = 1;
    if (!rc) rc = dyn_inspect(&next, 0, &json);
    if (rc) {
        mariadb_dyncol_free(&next);
        return rc;
    }
    dyn_clear(d);
    d->packed = next;
    d->json_compatible = json;
    return 0;
}

API int xl_mysql_dyn_find(void *handle, int number, const char *key, size_t size, int exists, void **result)
{
    MysqlDyn *d = handle;
    MYSQL_LEX_STRING name = {(char *)(key ? key : ""), size};
    *result = NULL;
    if (number < -1 || number > UINT16_MAX || size > MAX_NAME_LENGTH || (!key && size))
        return ER_DYNCOL_DATA;
    if (exists) return number < 0 ? mariadb_dyncol_exists_named(&d->packed, &name) :
                                     mariadb_dyncol_exists_num(&d->packed, number);
    MysqlDyn *list = xl_mysql_dyn_new(0, 1);
    if (!list) return ER_DYNCOL_RESOURCE;
    int rc = number < 0 ? mariadb_dyncol_get_named(&d->packed, &name, list->values) :
                          mariadb_dyncol_get_num(&d->packed, number, list->values);
    if (rc || list->values->type == DYN_COL_NULL) {
        xl_mysql_dyn_close(list);
        return rc;
    }
    /* count stays zero so close only frees the local array, not the
     * returned string which belongs to d. */
    *result = list;
    return ER_DYNCOL_YES;
}

API int xl_mysql_dyn_key(void *list, unsigned index, int *number, void **key, size_t *size)
{
    MysqlDyn *d = list;
    *number = -1;
    *key = NULL;
    *size = 0;
    if (index >= d->count) return ER_DYNCOL_DATA;
    if (d->numbers) *number = (int)d->numbers[index];
    else if (d->keys) {
        *size = d->keys[index].length;
        *key = dyn_copy(d->keys[index].str, *size);
        if (!*key) return ER_DYNCOL_RESOURCE;
    }
    return 0;
}

API int xl_mysql_dyn_value(void *list, unsigned index, int64_t *integer, uint64_t *positive, double *real,
                           void **data, size_t *size, unsigned *charset, int *date, int *time, int *micros, int *negative)
{
    MysqlDyn *d = list;
    *integer = *positive = *charset = *size = 0;
    *real = 0;
    *data = NULL;
    *date = *time = *micros = *negative = 0;
    if (!d->values || index >= (d->foreign ? d->count : d->capacity)) return ER_DYNCOL_DATA;
    DYNAMIC_COLUMN_VALUE *v = d->values + index;
    MYSQL_TIME *t = &v->x.time_value;
    switch (v->type) {
    case DYN_COL_INT: *integer = v->x.long_value; break;
    case DYN_COL_UINT: *positive = v->x.ulong_value; break;
    case DYN_COL_DOUBLE: *real = v->x.double_value; break;
    case DYN_COL_STRING: case DYN_COL_DYNCOL:
        if (v->type == DYN_COL_STRING) *charset = v->x.string.charset->nr;
        *size = v->x.string.value.length;
        *data = dyn_copy(v->x.string.value.str, *size);
        if (!*data) return ER_DYNCOL_RESOURCE;
        break;
    case DYN_COL_DATE: case DYN_COL_TIME: case DYN_COL_DATETIME:
        if (v->type != DYN_COL_TIME) *date = t->year * 10000 + t->month * 100 + t->day;
        if (v->type != DYN_COL_DATE) {
            *time = t->hour * 10000 + t->minute * 100 + t->second;
            *micros = t->second_part;
            *negative = !!t->neg;
        }
        break;
    default: return ER_DYNCOL_FORMAT;
    }
    return (int)v->type;
}

static int dyn_output(DYNAMIC_COLUMN *value, void **data, size_t *size)
{
    *size = value->length;
    *data = dyn_copy(value->str, *size);
    return *data ? 0 : ER_DYNCOL_RESOURCE;
}

API int xl_mysql_dyn_output(void *handle, int json, void **data, size_t *size)
{
    MysqlDyn *d = handle;
    *data = NULL;
    *size = 0;
    if (!json) return dyn_output(&d->packed, data, size);
    /* Only ask the SDK to quote strings in its own JSON character set.
     * It has no portable conversion path for arbitrary binary data. */
    if (!d->json_compatible) return ER_DYNCOL_UNKNOWN_CHARSET;
    DYNAMIC_COLUMN text = {0};
    int rc = mariadb_dyncol_json(&d->packed, &text);
    if (!rc) rc = dyn_output(&text, data, size);
    mariadb_dyncol_free(&text);
    return rc;
}

API int xl_mysql_dyn_convert(void *item, int conversion, int64_t *integer, double *real, void **text, size_t *size)
{
    MysqlDyn *d = item;
    *integer = 0;
    *real = 0;
    *text = NULL;
    *size = 0;
    if (d->count != 1 || !d->values) return ER_DYNCOL_DATA;
    DYNAMIC_COLUMN_VALUE *v = d->values;
    if (conversion == DYN_COL_INT) {
        if (v->type == DYN_COL_DOUBLE && !(v->x.double_value >= -0x1p63 && v->x.double_value < 0x1p63))
            return ER_DYNCOL_LIMIT;
        /* The SDK accumulates signed digits and scans to a terminator.
         * set() appends that terminator. Keep the integer in range. */
        if (v->type == DYN_COL_STRING) {
            const char *s = v->x.string.value.str;
            size_t length = v->x.string.value.length;
            unsigned digits = 0;
            for (size_t i = 0; i < length; ++i) {
                if ((unsigned char)s[i] > 127) return ER_DYNCOL_DATA;
                if (s[i] >= '0' && s[i] <= '9' && ++digits > 18) return ER_DYNCOL_LIMIT;
            }
        }
        longlong result = 0;
        int rc = mariadb_dyncol_val_long(&result, v);
        *integer = result;
        return rc;
    }
    if (conversion == DYN_COL_DOUBLE) {
        /* Connector/C casts back to check precision. */
        if ((v->type == DYN_COL_UINT && (double)v->x.ulong_value >= 0x1p64) ||
            (v->type == DYN_COL_INT && (double)v->x.long_value >= 0x1p63)) return ER_DYNCOL_LIMIT;
        return mariadb_dyncol_val_double(real, v);
    }
    if (conversion != DYN_COL_STRING || v->type == DYN_COL_DYNCOL) return ER_DYNCOL_DATA;
    MARIADB_CHARSET_INFO *cs = v->type == DYN_COL_STRING ? v->x.string.charset : mariadb_get_charset_by_nr(33);
    if (!cs) return ER_DYNCOL_UNKNOWN_CHARSET;
    /* json(empty) initializes an SDK-owned dynamic string with length
     * zero and the SDK growth policy for subsequent val_str appends. */
    DYNAMIC_COLUMN empty = {0}, buffer = {0};
    int rc = mariadb_dyncol_json(&empty, &buffer);
    if (!rc) rc = mariadb_dyncol_val_str(&buffer, v, cs, 0);
    if (!rc) rc = dyn_output(&buffer, text, size);
    mariadb_dyncol_free(&buffer);
    return rc;
}

#else

/* Keep the same bridge ABI without referring to an unavailable SDK
 * symbol. No handle can be opened on these builds. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
API int xl_mysql_dyn_restore(void *handle, const char *data, size_t size)
{
    return -6;
}

API int xl_mysql_dyn_available(void)
{
    return 0;
}

API void *xl_mysql_dyn_new(int named, unsigned slots)
{
    return NULL;
}

API void xl_mysql_dyn_close(void *handle)
{
    return;
}

API int xl_mysql_dyn_set(void *handle, int number, const char *key, size_t size, int type,
                     int64_t integer, uint64_t positive, double real, const char *data, size_t length,
                     unsigned charset, int date, int time, int micros, int negative, void *child)
{
    return -6;
}

API int xl_mysql_dyn_apply(void *handle, void *edits, int replace)
{
    return -6;
}

API int xl_mysql_dyn_check(void *handle)
{
    return -6;
}

API int xl_mysql_dyn_named(void *handle)
{
    return -6;
}

API int xl_mysql_dyn_count(void *handle)
{
    return -6;
}

API int xl_mysql_dyn_compare(const char *a, size_t alen, const char *b, size_t blen)
{
    return -6;
}

API int xl_mysql_dyn_find(void *handle, int number, const char *key, size_t size, int exists, void **result)
{
    return -6;
}

API int xl_mysql_dyn_list(void *handle, int mode, void **result)
{
    return -6;
}

API int xl_mysql_dyn_key(void *list, unsigned index, int *number, void **key, size_t *size)
{
    return -6;
}

API int xl_mysql_dyn_value(void *list, unsigned index, int64_t *integer, uint64_t *positive, double *real,
                       void **data, size_t *size, unsigned *charset, int *date, int *time, int *micros, int *negative)
{
    return -6;
}

API int xl_mysql_dyn_output(void *handle, int json, void **data, size_t *size)
{
    return -6;
}

API int xl_mysql_dyn_convert(void *item, int conversion, int64_t *integer, double *real, void **text, size_t *size)
{
    return -6;
}

#pragma GCC diagnostic pop
#endif
