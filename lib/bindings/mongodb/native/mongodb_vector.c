#include "mongodb_internal.h"
#include "../include/mongodb_binding_abi.h"
#include <limits.h>

/* Keep a private document with one binary value. No later operation resizes
 * this document, so its views remain valid across writes. Never cache an
 * iterator pointing into a caller's document or a temporary xlang buffer. */
enum { XL_VECTOR_INT8 = 1, XL_VECTOR_FLOAT32, XL_VECTOR_PACKED_BIT };

typedef struct {
    bson_t *storage;
    int kind;
    bson_error_t error;
    union {
        bson_vector_int8_view_t i8;
        bson_vector_float32_view_t f32;
        bson_vector_packed_bit_view_t bits;
    } view;
} MongoVector;

API void *xl_bson_vector_new(void)
{
    MongoVector *vector = calloc(1, sizeof(*vector));
    if (!vector) return NULL;
    vector->storage = bson_new();
    if (!vector->storage) {
        free(vector);
        return NULL;
    }
    return vector;
}

API void xl_bson_vector_close(void *handle)
{
    MongoVector *v = handle;
    if (v) {
        bson_destroy(v->storage);
        free(v);
    }
}

static bool vector_field(MongoVector *v, bson_iter_t *field)
{
    return bson_iter_init(field, v->storage) && bson_iter_next(field);
}

static bool vector_bind(MongoVector *v, int kind)
{
    bson_iter_t field;
    if (!vector_field(v, &field)) return false;
    switch (kind) {
    case XL_VECTOR_INT8:
        if (!bson_vector_int8_view_from_iter(&v->view.i8, &field)) return false;
        break;
    case XL_VECTOR_FLOAT32:
        if (!bson_vector_float32_view_from_iter(&v->view.f32, &field)) return false;
        break;
    case XL_VECTOR_PACKED_BIT:
        if (!bson_vector_packed_bit_view_from_iter(&v->view.bits, &field)) return false;
        break;
    default:
        return false;
    }
    v->kind = kind;
    return true;
}

API int64_t xl_bson_vector_data_length(int kind, int64_t count)
{
    if (count < 0) return 0;
    switch (kind) {
    case XL_VECTOR_INT8: return bson_vector_int8_binary_data_length((size_t)count);
    case XL_VECTOR_FLOAT32: return bson_vector_float32_binary_data_length((size_t)count);
    case XL_VECTOR_PACKED_BIT: return bson_vector_packed_bit_binary_data_length((size_t)count);
    default: return 0;
    }
}

API bool xl_bson_vector_init(void *handle, int kind, int64_t count)
{
    MongoVector *v = handle;
    int64_t size = xl_bson_vector_data_length(kind, count);
    /* A document with one binary field named "v" needs 13 more bytes. */
    if (!size || (uint64_t)size > BSON_MAX_SIZE - 13) return false;
    bool ok;
    switch (kind) {
    case XL_VECTOR_INT8:
        ok = bson_append_vector_int8_uninit(v->storage, "v", 1, (size_t)count, &v->view.i8);
        break;
    case XL_VECTOR_FLOAT32:
        ok = bson_append_vector_float32_uninit(v->storage, "v", 1, (size_t)count, &v->view.f32);
        break;
    case XL_VECTOR_PACKED_BIT:
        ok = bson_append_vector_packed_bit_uninit(v->storage, "v", 1, (size_t)count, &v->view.bits);
        break;
    default: return false;
    }
    bson_iter_t field;
    if (!ok || !vector_field(v, &field)) return false;
    uint8_t *binary = NULL;
    uint32_t length = 0;
    bson_iter_overwrite_binary(&field, BSON_SUBTYPE_VECTOR, &length, &binary);
    if (!binary || length != (uint32_t)size) return false;
    memset(binary + BSON_VECTOR_HEADER_LEN, 0, length - BSON_VECTOR_HEADER_LEN);
    v->kind = kind;
    return true;
}

API bool xl_bson_vector_binary(void *handle, xbytesview data)
{
    MongoVector *v = handle;
    if (!data.Data || data.Size < BSON_VECTOR_HEADER_LEN || data.Size > BSON_MAX_SIZE - 13) return false;
    uint32_t size = (uint32_t)data.Size;
    int kind;
    if (bson_vector_int8_const_view_init(NULL, data.Data, size)) kind = XL_VECTOR_INT8;
    else if (bson_vector_float32_const_view_init(NULL, data.Data, size)) kind = XL_VECTOR_FLOAT32;
    else if (bson_vector_packed_bit_const_view_init(NULL, data.Data, size)) kind = XL_VECTOR_PACKED_BIT;
    else return false;
    if (!bson_append_binary(v->storage, "v", 1, BSON_SUBTYPE_VECTOR, data.Data, size)) return false;

    bson_iter_t field;
    if (!vector_field(v, &field)) return false;
    uint8_t *owned = NULL;
    uint32_t length = 0;
    bson_iter_overwrite_binary(&field, BSON_SUBTYPE_VECTOR, &length, &owned);
    if (!owned || length != size) return false;
    v->kind = kind;
    if (kind == XL_VECTOR_INT8) return bson_vector_int8_view_init(&v->view.i8, owned, length);
    if (kind == XL_VECTOR_FLOAT32) return bson_vector_float32_view_init(&v->view.f32, owned, length);
    return bson_vector_packed_bit_view_init(&v->view.bits, owned, length);
}

API bool xl_bson_vector_field(void *handle, const bson_iter_t *field)
{
    MongoVector *v = handle;
    int kind;
    if (bson_vector_int8_const_view_from_iter(NULL, field)) kind = XL_VECTOR_INT8;
    else if (bson_vector_float32_const_view_from_iter(NULL, field)) kind = XL_VECTOR_FLOAT32;
    else if (bson_vector_packed_bit_const_view_from_iter(NULL, field)) kind = XL_VECTOR_PACKED_BIT;
    else return false;
    return bson_append_iter(v->storage, "v", 1, field) && vector_bind(v, kind);
}

API unsigned int xl_bson_vector_array(void *handle, int kind, const bson_t *array)
{
    MongoVector *v = handle;
    bson_iter_t it;
    if (!bson_iter_init(&it, array)) return BSON_VECTOR_ERROR_ARRAY_KEY;
    bool ok;
    switch (kind) {
    case XL_VECTOR_INT8:
        ok = bson_append_vector_int8_from_array(v->storage, "v", 1, &it, &v->error);
        break;
    case XL_VECTOR_FLOAT32:
        ok = bson_append_vector_float32_from_array(v->storage, "v", 1, &it, &v->error);
        break;
    case XL_VECTOR_PACKED_BIT:
        ok = bson_append_vector_packed_bit_from_array(v->storage, "v", 1, &it, &v->error);
        break;
    default: return BSON_VECTOR_ERROR_ARRAY_ELEMENT_TYPE;
    }
    if (!ok) return v->error.code ? v->error.code : BSON_VECTOR_ERROR_MAX_SIZE;
    return vector_bind(v, kind) ? 0 : BSON_VECTOR_ERROR_MAX_SIZE;
}

API xstrview xl_bson_vector_error(void *handle)
{
    MongoVector *v = handle;
    return (xstrview){v->error.message, strlen(v->error.message)};
}

API int xl_bson_vector_kind(void *handle)
{
    return ((MongoVector *)handle)->kind;
}

API int64_t xl_bson_vector_length(void *handle)
{
    MongoVector *v = handle;
    if (v->kind == XL_VECTOR_INT8) return (int64_t)bson_vector_int8_view_length(v->view.i8);
    if (v->kind == XL_VECTOR_FLOAT32) return (int64_t)bson_vector_float32_view_length(v->view.f32);
    return (int64_t)bson_vector_packed_bit_view_length(v->view.bits);
}

API xbytesview xl_bson_vector_bytes(void *handle)
{
    bson_iter_t field;
    if (!vector_field(handle, &field)) return (xbytesview){0};
    return xl_bson_binary(&field);
}

API xbytesview xl_bson_vector_i8_bytes(void *handle)
{
    MongoVector *v = handle;
    if (v->kind != XL_VECTOR_INT8) return (xbytesview){0};
    bson_vector_int8_const_view_t view = bson_vector_int8_view_as_const(v->view.i8);
    return (xbytesview){(const uint8_t *)bson_vector_int8_const_view_pointer(view),
                        bson_vector_int8_const_view_length(view)};
}

API bool xl_bson_vector_write_i8_bytes(void *handle, int64_t index, xbytesview bytes)
{
    MongoVector *v = handle;
    if (v->kind != XL_VECTOR_INT8 || index < 0) return false;
    size_t length = bson_vector_int8_view_length(v->view.i8);
    if ((size_t)index > length || bytes.Size > length - (size_t)index || (bytes.Size && !bytes.Data)) return false;
    if (bytes.Size) memmove(bson_vector_int8_view_pointer(v->view.i8) + index, bytes.Data, bytes.Size);
    return true;
}

API int xl_bson_vector_i8(void *handle, int64_t index)
{
    MongoVector *v = handle;
    int8_t value = 0;
    if (v->kind == XL_VECTOR_INT8) bson_vector_int8_view_read(v->view.i8, &value, 1, (size_t)index);
    return value;
}

API bool xl_bson_vector_set_i8(void *handle, int64_t index, int value)
{
    MongoVector *v = handle;
    if (v->kind != XL_VECTOR_INT8 || value < INT8_MIN || value > INT8_MAX) return false;
    int8_t x = (int8_t)value;
    return bson_vector_int8_view_write(v->view.i8, &x, 1, (size_t)index);
}

API double xl_bson_vector_float(void *handle, int64_t index)
{
    MongoVector *v = handle;
    float value = 0;
    if (v->kind == XL_VECTOR_FLOAT32) bson_vector_float32_view_read(v->view.f32, &value, 1, (size_t)index);
    return value;
}

API bool xl_bson_vector_set_float(void *handle, int64_t index, double value)
{
    MongoVector *v = handle;
    float x = (float)value;
    return v->kind == XL_VECTOR_FLOAT32 && bson_vector_float32_view_write(v->view.f32, &x, 1, (size_t)index);
}

API bool xl_bson_vector_bit(void *handle, int64_t index)
{
    MongoVector *v = handle;
    bool value = false;
    if (v->kind == XL_VECTOR_PACKED_BIT) bson_vector_packed_bit_view_unpack_bool(v->view.bits, &value, 1, (size_t)index);
    return value;
}

API bool xl_bson_vector_set_bit(void *handle, int64_t index, bool value)
{
    MongoVector *v = handle;
    return v->kind == XL_VECTOR_PACKED_BIT && bson_vector_packed_bit_view_pack_bool(v->view.bits, &value, 1, (size_t)index);
}

API int xl_bson_vector_padding(void *handle)
{
    MongoVector *v = handle;
    return v->kind == XL_VECTOR_PACKED_BIT ? (int)bson_vector_packed_bit_view_padding(v->view.bits) : 0;
}

API int xl_bson_vector_packed_byte(void *handle, int64_t offset)
{
    MongoVector *v = handle;
    uint8_t value;
    if (v->kind != XL_VECTOR_PACKED_BIT ||
        !bson_vector_packed_bit_view_read_packed(v->view.bits, &value, 1, (size_t)offset)) return -1;
    return value;
}

API bool xl_bson_vector_pack(void *handle, int64_t offset, xbytesview bytes)
{
    MongoVector *v = handle;
    if (v->kind != XL_VECTOR_PACKED_BIT || offset < 0) return false;
    if (!bytes.Size) return (size_t)offset <= bson_vector_packed_bit_view_length_bytes(v->view.bits);
    return bytes.Data && bson_vector_packed_bit_view_write_packed(v->view.bits, bytes.Data, bytes.Size, (size_t)offset);
}

/* Expand into scratch storage first. A failed nested array append can leave
 * its destination with a prefix of the array. Never expose it to the caller. */
API bool xl_bson_append_vector_array(bson_t *doc, const char *key, void *handle)
{
    MongoVector *v = handle;
    bson_t scratch = BSON_INITIALIZER;
    bool ok;
    if (v->kind == XL_VECTOR_INT8)
        ok = bson_append_array_from_vector_int8(&scratch, "v", 1, bson_vector_int8_view_as_const(v->view.i8));
    else if (v->kind == XL_VECTOR_FLOAT32)
        ok = bson_append_array_from_vector_float32(&scratch, "v", 1, bson_vector_float32_view_as_const(v->view.f32));
    else
        ok = bson_append_array_from_vector_packed_bit(&scratch, "v", 1, bson_vector_packed_bit_view_as_const(v->view.bits));
    bson_iter_t it;
    ok = ok && bson_iter_init(&it, &scratch) && bson_iter_next(&it) && bson_append_iter(doc, key, -1, &it);
    bson_destroy(&scratch);
    return ok;
}

API bool xl_bson_expand_vector(bson_t *doc, const char *key, const bson_iter_t *field)
{
    bson_t scratch = BSON_INITIALIZER;
    bson_iter_t it;
    bool ok = bson_append_array_from_vector(&scratch, "v", 1, field) &&
              bson_iter_init(&it, &scratch) && bson_iter_next(&it) && bson_append_iter(doc, key, -1, &it);
    bson_destroy(&scratch);
    return ok;
}

API void *xl_bson_vectors_new(void)
{
    return bson_array_builder_new();
}

API void xl_bson_vectors_close(void *builder)
{
    bson_array_builder_destroy(builder);
}

API bool xl_bson_vectors_add(void *builder, void *handle, bool nested)
{
    MongoVector *v = handle;
    if (nested) {
        bson_iter_t it;
        return vector_field(v, &it) && bson_array_builder_append_array_from_vector(builder, &it);
    }
    if (v->kind == XL_VECTOR_INT8)
        return bson_array_builder_append_vector_int8_elements(builder, bson_vector_int8_view_as_const(v->view.i8));
    if (v->kind == XL_VECTOR_FLOAT32)
        return bson_array_builder_append_vector_float32_elements(builder, bson_vector_float32_view_as_const(v->view.f32));
    return bson_array_builder_append_vector_packed_bit_elements(builder, bson_vector_packed_bit_view_as_const(v->view.bits));
}

API bool xl_bson_vectors_add_field(void *builder, const bson_iter_t *field)
{
    return bson_array_builder_append_vector_elements(builder, field);
}

API bool xl_bson_vectors_finish(void *builder, bson_t *doc, const char *key)
{
    bson_t array;
    if (!bson_array_builder_build(builder, &array)) return false;
    bool ok = bson_append_array(doc, key, -1, &array);
    bson_destroy(&array);
    return ok;
}
