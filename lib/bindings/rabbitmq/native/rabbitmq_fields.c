#include "rabbitmq_fields.h"

#include <limits.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32) && defined(XL_SERVICE_BUILD_DLL)
#define API __declspec(dllexport)
#else
#define API
#endif

/* The locked rabbitmq-c decoders check depth from the entries of the root table. */
enum { MAX_FIELD_DEPTH = 101 };

struct xl_rabbit_field {
    amqp_field_value_t native;
    atomic_size_t refs;
    size_t wire_size;
    unsigned int depth;
    int count;
    int filled;
    size_t keys_remaining;
    char *next_key;
    xl_rabbit_field **children;
};

static xl_rabbit_field *new_field(uint8_t kind, size_t wire_size, size_t tail_bytes)
{
    if (tail_bytes > SIZE_MAX - sizeof(xl_rabbit_field)) return NULL;
    xl_rabbit_field *field = calloc(1, sizeof(*field) + tail_bytes);
    if (field) {
        field->native.kind = kind;
        atomic_init(&field->refs, 1);
        field->wire_size = wire_size;
    }
    return field;
}

#define DEFINE_SCALAR(NAME, TYPE, TAG, SLOT, SIZE, CONTENT)     \
    API void *xl_rabbit_field_##NAME(TYPE value)    \
    {                                                        \
        xl_rabbit_field *field = new_field(TAG, 1 + SIZE, 0); \
        if (field) field->native.value.SLOT = (CONTENT);      \
        return field;                                        \
    }

DEFINE_SCALAR(boolean, int, AMQP_FIELD_KIND_BOOLEAN, boolean, 1, value != 0)
DEFINE_SCALAR(i8, int8_t, AMQP_FIELD_KIND_I8, i8, 1, value)
DEFINE_SCALAR(u8, uint8_t, AMQP_FIELD_KIND_U8, u8, 1, value)
DEFINE_SCALAR(i16, int16_t, AMQP_FIELD_KIND_I16, i16, 2, value)
DEFINE_SCALAR(u16, uint16_t, AMQP_FIELD_KIND_U16, u16, 2, value)
DEFINE_SCALAR(i32, int32_t, AMQP_FIELD_KIND_I32, i32, 4, value)
DEFINE_SCALAR(u32, uint32_t, AMQP_FIELD_KIND_U32, u32, 4, value)
DEFINE_SCALAR(i64, int64_t, AMQP_FIELD_KIND_I64, i64, 8, value)
DEFINE_SCALAR(u64, uint64_t, AMQP_FIELD_KIND_U64, u64, 8, value)
DEFINE_SCALAR(f32, float, AMQP_FIELD_KIND_F32, f32, 4, value)
DEFINE_SCALAR(f64, double, AMQP_FIELD_KIND_F64, f64, 8, value)
DEFINE_SCALAR(timestamp, uint64_t, AMQP_FIELD_KIND_TIMESTAMP, u64, 8, value)
#undef DEFINE_SCALAR

API void *xl_rabbit_field_decimal(uint8_t scale, uint32_t value)
{
    xl_rabbit_field *field = new_field(AMQP_FIELD_KIND_DECIMAL, 6, 0);
    if (field) field->native.value.decimal = (amqp_decimal_t){scale, value};
    return field;
}

API void *xl_rabbit_field_void(void)
{
    return new_field(AMQP_FIELD_KIND_VOID, 1, 0);
}

static xl_rabbit_field *new_bytes(uint8_t kind, const char *data, size_t size)
{
    if (size > UINT32_MAX || size > SIZE_MAX - 5 || (!data && size > 0)) return NULL;
    xl_rabbit_field *field = new_field(kind, 5 + size, size);
    if (!field) return NULL;
    void *bytes = field + 1;
    if (size > 0) memcpy(bytes, data, size);
    field->native.value.bytes = (amqp_bytes_t){size, bytes};
    return field;
}

API void *xl_rabbit_field_text(const char *data, size_t size)
{
    return new_bytes(AMQP_FIELD_KIND_UTF8, data, size);
}

API void *xl_rabbit_field_bytes(const char *data, size_t size)
{
    return new_bytes(AMQP_FIELD_KIND_BYTES, data, size);
}

API void *xl_rabbit_field_container(int table, int count, size_t key_bytes)
{
    if (count < 0 || (!table && key_bytes != 0)) return NULL;
    size_t entry_size = table ? sizeof(amqp_table_entry_t) : sizeof(amqp_field_value_t);
    size_t row_size = entry_size + sizeof(xl_rabbit_field *);
    if ((size_t)count > (SIZE_MAX - key_bytes) / row_size) return NULL;
    size_t tail = (size_t)count * row_size + key_bytes;
    xl_rabbit_field *field = new_field(table ? AMQP_FIELD_KIND_TABLE : AMQP_FIELD_KIND_ARRAY, 5, tail);
    if (!field) return NULL;

    /* Both native entry types contain the field-value union with native pointer alignment. */
    unsigned char *entries = (unsigned char *)(field + 1);
    field->children = (xl_rabbit_field **)(entries + (size_t)count * entry_size);
    field->count = count;
    field->keys_remaining = key_bytes;
    field->next_key = (char *)(field->children + count);
    if (table) field->native.value.table.entries = count ? (amqp_table_entry_t *)entries : NULL;
    else field->native.value.array.entries = count ? (amqp_field_value_t *)entries : NULL;
    return field;
}

static int retain(xl_rabbit_field *field)
{
    size_t current = atomic_load_explicit(&field->refs, memory_order_relaxed);
    while (current != SIZE_MAX) {
        if (atomic_compare_exchange_weak_explicit(&field->refs, &current, current + 1,
                                                  memory_order_relaxed, memory_order_relaxed)) return 1;
    }
    return 0;
}

API int xl_rabbit_field_append(void *target, const char *key, size_t key_size, void *item)
{
    xl_rabbit_field *container = target;
    xl_rabbit_field *value = item;
    if (!container || !value || container == value || container->filled >= container->count ||
        value->filled != value->count) return AMQP_STATUS_INVALID_PARAMETER;
    int table = container->native.kind == AMQP_FIELD_KIND_TABLE;
    if (key_size > UINT8_MAX || (!key && key_size > 0) ||
        (table ? key_size > container->keys_remaining : key_size != 0)) return AMQP_STATUS_INVALID_PARAMETER;
    if (value->depth >= MAX_FIELD_DEPTH) return AMQP_STATUS_INVALID_PARAMETER;
    size_t overhead = table ? 1 + key_size : 0;
    uint64_t content_size = (uint64_t)overhead + value->wire_size + (container->wire_size - 5);
    if (content_size > UINT32_MAX || content_size > SIZE_MAX - 5) {
        return AMQP_STATUS_TABLE_TOO_BIG;
    }
    if (!retain(value)) return AMQP_STATUS_NO_MEMORY;

    int index = container->filled++;
    if (table) {
        amqp_table_entry_t *entry = &container->native.value.table.entries[index];
        entry->key = (amqp_bytes_t){key_size, container->next_key};
        if (key_size > 0) memcpy(container->next_key, key, key_size);
        container->next_key += key_size;
        container->keys_remaining -= key_size;
        entry->value = value->native;
        container->native.value.table.num_entries = container->filled;
    } else {
        container->native.value.array.entries[index] = value->native;
        container->native.value.array.num_entries = container->filled;
    }
    container->children[index] = value;
    unsigned int depth = value->depth + 1;
    if (depth > container->depth) container->depth = depth;
    container->wire_size = (size_t)content_size + 5;
    return AMQP_STATUS_OK;
}

API void xl_rabbit_field_release(void *handle)
{
    xl_rabbit_field *field = handle;
    if (!field || atomic_fetch_sub_explicit(&field->refs, 1, memory_order_acq_rel) != 1) return;
    for (int i = 0; i < field->filled; ++i) xl_rabbit_field_release(field->children[i]);
    free(field);
}

size_t xl_rabbit_field_size(const xl_rabbit_field *field)
{
    return field->wire_size;
}

int xl_rabbit_field_table(const xl_rabbit_field *field, amqp_table_t *out)
{
    if (!field) {
        *out = amqp_empty_table;
        return 1;
    }
    if (field->native.kind != AMQP_FIELD_KIND_TABLE || field->count != field->filled) return 0;
    *out = field->native.value.table;
    return 1;
}

API int xl_rabbit_field_kind(void *handle)
{
    const xl_rabbit_field *field = handle;
    return field->native.kind;
}

API int xl_rabbit_field_count(void *handle)
{
    const xl_rabbit_field *field = handle;
    return field->filled;
}

API void *xl_rabbit_field_element(void *handle, int index)
{
    const xl_rabbit_field *field = handle;
    if (index < 0 || index >= field->filled) return NULL;
    xl_rabbit_field *item = field->children[index];
    return retain(item) ? item : NULL;
}

API void xl_rabbit_field_key(void *handle, int index, xstrview *out)
{
    const xl_rabbit_field *field = handle;
    *out = (xstrview){0};
    if (field->native.kind != AMQP_FIELD_KIND_TABLE || index < 0 || index >= field->filled) return;
    amqp_bytes_t key = field->native.value.table.entries[index].key;
    *out = (xstrview){key.bytes, key.len};
}

API int64_t xl_rabbit_field_signed(void *handle)
{
    const xl_rabbit_field *field = handle;
    switch (field->native.kind) {
        case AMQP_FIELD_KIND_I8: return field->native.value.i8;
        case AMQP_FIELD_KIND_I16: return field->native.value.i16;
        case AMQP_FIELD_KIND_I32: return field->native.value.i32;
        case AMQP_FIELD_KIND_I64: return field->native.value.i64;
        default: return 0;
    }
}

API uint64_t xl_rabbit_field_unsigned(void *handle)
{
    const xl_rabbit_field *field = handle;
    switch (field->native.kind) {
        case AMQP_FIELD_KIND_BOOLEAN: return field->native.value.boolean != 0;
        case AMQP_FIELD_KIND_U8: return field->native.value.u8;
        case AMQP_FIELD_KIND_U16: return field->native.value.u16;
        case AMQP_FIELD_KIND_U32: return field->native.value.u32;
        case AMQP_FIELD_KIND_TIMESTAMP:
        case AMQP_FIELD_KIND_U64: return field->native.value.u64;
        default: return 0;
    }
}

API float xl_rabbit_field_read_f32(void *handle)
{
    const xl_rabbit_field *field = handle;
    return field->native.kind == AMQP_FIELD_KIND_F32 ? field->native.value.f32 : 0;
}

API double xl_rabbit_field_read_f64(void *handle)
{
    const xl_rabbit_field *field = handle;
    return field->native.kind == AMQP_FIELD_KIND_F64 ? field->native.value.f64 : 0;
}

API void xl_rabbit_field_read_decimal(void *handle, uint8_t *scale, uint32_t *value)
{
    const xl_rabbit_field *field = handle;
    amqp_decimal_t decimal = {0};
    if (field->native.kind == AMQP_FIELD_KIND_DECIMAL) decimal = field->native.value.decimal;
    *scale = decimal.decimals;
    *value = decimal.value;
}

API void xl_rabbit_field_read_text(void *handle, xstrview *out)
{
    const xl_rabbit_field *field = handle;
    *out = (xstrview){0};
    if (field->native.kind == AMQP_FIELD_KIND_UTF8) {
        amqp_bytes_t text = field->native.value.bytes;
        *out = (xstrview){text.bytes, text.len};
    }
}

API void xl_rabbit_field_read_bytes(void *handle, xbytesview *out)
{
    const xl_rabbit_field *field = handle;
    *out = (xbytesview){0};
    if (field->native.kind == AMQP_FIELD_KIND_BYTES) {
        amqp_bytes_t bytes = field->native.value.bytes;
        *out = (xbytesview){bytes.bytes, bytes.len};
    }
}

API size_t xl_rabbit_table_encoded_size(void *handle)
{
    xl_rabbit_field *field = handle;
    amqp_table_t table;
    /* The outer table has a four-byte length but no field type tag. */
    return field && xl_rabbit_field_table(field, &table) ? field->wire_size - 1 : 0;
}

static int encode_table(amqp_table_t *table, char *data, size_t length)
{
    size_t encoded = 0;
    int result = amqp_encode_table((amqp_bytes_t){length, data}, table, &encoded);
    if (result != AMQP_STATUS_OK) return result;
    return encoded == length ? AMQP_STATUS_OK : AMQP_STATUS_BAD_AMQP_DATA;
}

API int xl_rabbit_table_encode_into(void *handle, char *data, size_t size, size_t start)
{
    xl_rabbit_field *field = handle;
    amqp_table_t table;
    if (!field || !xl_rabbit_field_table(field, &table) || start > size) {
        return AMQP_STATUS_INVALID_PARAMETER;
    }
    /* rabbitmq-c can write a partial table before reporting a short buffer.
       Check the full size first, then restrict the encoder to this table. */
    size_t length = field->wire_size - 1;
    if (length > size - start) return AMQP_STATUS_TABLE_TOO_BIG;
    if (!data) return AMQP_STATUS_INVALID_PARAMETER;
    return encode_table(&table, data + start, length);
}

API int xl_rabbit_field_encode(void *handle, void **data, size_t *length)
{
    xl_rabbit_field *field = handle;
    *data = NULL;
    *length = 0;
    amqp_table_t table;
    if (!field || !xl_rabbit_field_table(field, &table)) return AMQP_STATUS_INVALID_PARAMETER;
    amqp_bytes_t buffer = {field->wire_size - 1, malloc(field->wire_size - 1)};
    if (!buffer.bytes) return AMQP_STATUS_NO_MEMORY;

    int result = encode_table(&table, buffer.bytes, buffer.len);
    if (result != AMQP_STATUS_OK) {
        free(buffer.bytes);
        return result;
    }
    *data = buffer.bytes;
    *length = buffer.len;
    return AMQP_STATUS_OK;
}

static int copy_field(const amqp_field_value_t *value, unsigned int depth, xl_rabbit_field **out);

static int copy_container(const amqp_field_value_t *value, unsigned int depth, xl_rabbit_field **out)
{
    int table = value->kind == AMQP_FIELD_KIND_TABLE;
    int count = table ? value->value.table.num_entries : value->value.array.num_entries;
    size_t key_bytes = 0;
    if (table) {
        for (int i = 0; i < count; ++i) {
            size_t size = value->value.table.entries[i].key.len;
            if (size > UINT8_MAX || size > SIZE_MAX - key_bytes) return AMQP_STATUS_BAD_AMQP_DATA;
            key_bytes += size;
        }
    }
    xl_rabbit_field *result = xl_rabbit_field_container(table, count, key_bytes);
    if (!result) return AMQP_STATUS_NO_MEMORY;
    for (int i = 0; i < count; ++i) {
        amqp_bytes_t key = table ? value->value.table.entries[i].key : amqp_empty_bytes;
        const amqp_field_value_t *source = table ? &value->value.table.entries[i].value : &value->value.array.entries[i];
        xl_rabbit_field *child = NULL;
        int status = copy_field(source, depth + 1, &child);
        if (status == AMQP_STATUS_OK) status = xl_rabbit_field_append(result, key.bytes, key.len, child);
        xl_rabbit_field_release(child);
        if (status != AMQP_STATUS_OK) {
            xl_rabbit_field_release(result);
            return status;
        }
    }
    *out = result;
    return AMQP_STATUS_OK;
}

static int copy_field(const amqp_field_value_t *value, unsigned int depth, xl_rabbit_field **out)
{
    if (depth > MAX_FIELD_DEPTH) return AMQP_STATUS_BAD_AMQP_DATA;
    size_t size;
    switch (value->kind) {
        case AMQP_FIELD_KIND_BOOLEAN:
        case AMQP_FIELD_KIND_I8:
        case AMQP_FIELD_KIND_U8:
            size = 2;
            break;
        case AMQP_FIELD_KIND_I16:
        case AMQP_FIELD_KIND_U16:
            size = 3;
            break;
        case AMQP_FIELD_KIND_I32:
        case AMQP_FIELD_KIND_U32:
        case AMQP_FIELD_KIND_F32:
            size = 5;
            break;
        case AMQP_FIELD_KIND_I64:
        case AMQP_FIELD_KIND_U64:
        case AMQP_FIELD_KIND_F64:
        case AMQP_FIELD_KIND_TIMESTAMP:
            size = 9;
            break;
        case AMQP_FIELD_KIND_DECIMAL:
            size = 6;
            break;
        case AMQP_FIELD_KIND_VOID:
            size = 1;
            break;
        case AMQP_FIELD_KIND_UTF8:
        case AMQP_FIELD_KIND_BYTES:
            *out = new_bytes(value->kind, value->value.bytes.bytes, value->value.bytes.len);
            return *out ? AMQP_STATUS_OK : AMQP_STATUS_NO_MEMORY;
        case AMQP_FIELD_KIND_ARRAY:
        case AMQP_FIELD_KIND_TABLE:
            return copy_container(value, depth, out);
        default:
            return AMQP_STATUS_BAD_AMQP_DATA;
    }
    *out = new_field(value->kind, size, 0);
    if (!*out) return AMQP_STATUS_NO_MEMORY;
    (*out)->native = *value;
    return AMQP_STATUS_OK;
}

int xl_rabbit_field_snapshot_table(const amqp_table_t *table, void **out)
{
    amqp_field_value_t value = {.kind = AMQP_FIELD_KIND_TABLE, .value.table = *table};
    xl_rabbit_field *snapshot = NULL;
    int status = copy_field(&value, 0, &snapshot);
    *out = snapshot;
    return status;
}

static int decode_table(const char *data, size_t size, size_t start, void **out, size_t *next,
                        amqp_pool_t *pool)
{
    *out = NULL;
    *next = start;
    if (!data || start > size || size - start < 4) return AMQP_STATUS_BAD_AMQP_DATA;
    const unsigned char *prefix = (const unsigned char *)data + start;
    uint32_t payload = (uint32_t)prefix[0] << 24 | (uint32_t)prefix[1] << 16 |
                       (uint32_t)prefix[2] << 8 | (uint32_t)prefix[3];
    if (payload > size - start - 4) return AMQP_STATUS_BAD_AMQP_DATA;
    amqp_bytes_t input = {(size_t)payload + 4, (void *)prefix};
    amqp_table_t table;
    size_t offset = 0;
    int status = amqp_decode_table(input, pool, &table, &offset);
    if (status == AMQP_STATUS_OK) {
        status = offset == input.len ? xl_rabbit_field_snapshot_table(&table, out) : AMQP_STATUS_BAD_AMQP_DATA;
    }
    if (status == AMQP_STATUS_OK) *next = start + offset;
    return status;
}

API int xl_rabbit_field_decode(const char *data, size_t size, size_t start, void **out, size_t *next)
{
    amqp_pool_t pool;
    init_amqp_pool(&pool, 4096);
    int status = decode_table(data, size, start, out, next, &pool);
    empty_amqp_pool(&pool);
    return status;
}

typedef struct {
    amqp_bytes_t input;
    amqp_pool_t pool;
} TableReader;

API void *xl_rabbit_tables_new(const char *data, size_t size)
{
    if (size && !data) return NULL;
    TableReader *reader = calloc(1, sizeof(*reader));
    if (!reader) return NULL;
    if (size) {
        reader->input = amqp_bytes_malloc_dup((amqp_bytes_t){size, (void *)data});
        if (!reader->input.bytes) {
            free(reader);
            return NULL;
        }
    }
    init_amqp_pool(&reader->pool, 4096);
    return reader;
}

API void xl_rabbit_tables_free(void *handle)
{
    TableReader *reader = handle;
    if (!reader) return;
    empty_amqp_pool(&reader->pool);
    amqp_bytes_free(reader->input);
    free(reader);
}

API int xl_rabbit_tables_read(void *handle, size_t start, void **out, size_t *next)
{
    TableReader *reader = handle;
    if (!reader) {
        *out = NULL;
        *next = start;
        return AMQP_STATUS_INVALID_PARAMETER;
    }
    int status = decode_table(reader->input.bytes, reader->input.len, start, out, next, &reader->pool);
    /* All output, including nested strings and keys, now belongs to the snapshot. */
    recycle_amqp_pool(&reader->pool);
    return status;
}

API const char *xl_rabbit_field_error(int status)
{
    return amqp_error_string2(status);
}
