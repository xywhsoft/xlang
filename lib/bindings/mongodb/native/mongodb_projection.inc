// Included from mongodb_bson.c. BCON retains iterators into the input
// and child views into the output. Both owners live as long as the contexts.
// Only bridge-owned, balanced argument lists are ever passed to libbson.
typedef struct {
    bcon_extract_ctx_t read;
    bcon_append_ctx_t write;
    bson_t *input, *output;
    uint32_t size, limit;
} BsonProjection;

static bool projection_read(BsonProjection *p, ...)
{
    va_list args;
    va_start(args, p);
    bool ok = bcon_extract_ctx_va(p->input, &p->read, &args);
    va_end(args);
    return ok;
}

static void projection_write(BsonProjection *p, ...)
{
    va_list args;
    va_start(args, p);
    bcon_append_ctx_va(p->output, &p->write, &args);
    va_end(args);
}

API void *xl_bson_projection_new(const bson_t *source, int limit)
{
    if (!source || limit < 5) return NULL;
    BsonProjection *p = BSON_ALIGNED_ALLOC0(BsonProjection);
    p->input = bson_copy(source);
    p->output = bcon_new(NULL, (void *)NULL);
    bcon_extract_ctx_init(&p->read);
    bcon_append_ctx_init(&p->write);
    p->size = 5;
    p->limit = (uint32_t)limit;
    return p;
}

API void xl_bson_projection_destroy(void *handle)
{
    BsonProjection *p = handle;
    if (!p) return;
    while (p->write.n) BCON_APPEND_CTX(p->output, &p->write, "}");
    bson_destroy(p->output);
    bson_destroy(p->input);
    bson_free(p);
}

// Unlike output keys, input keys have no typed literal escape in BCON.
// For delimiters, search a copy of the current level's initial iterator.
static bool projection_literal(const char *key)
{
    return *key && strchr("{}[]", *key);
}

static bool projection_find(BsonProjection *p, const char *key, bson_iter_t *it)
{
    if (!projection_literal(key))
        return projection_read(p, key, BCONE_ITER(*it), (void *)NULL);
    if (!p->read.n) return bson_iter_init_find(it, p->input, key);
    *it = p->read.stack[p->read.n].iter;
    return bson_iter_find(it, key);
}

// 1 = success, 0 = no matching field, -1 = limit, -2 = unbalanced contexts.
API int xl_bson_projection_enter(void *handle, const char *key)
{
    BsonProjection *p = handle;
    if (p->read.n >= BCON_STACK_MAX - 1) return -1;
    if (!projection_literal(key))
        return projection_read(p, key, "{", (void *)NULL);
    bson_iter_t it;
    if (!projection_find(p, key, &it) || !BSON_ITER_HOLDS_DOCUMENT(&it)) return 0;
    bcon_extract_ctx_frame_t *child = &p->read.stack[p->read.n + 1];
    if (!bson_iter_recurse(&it, &child->iter)) return 0;
    child->is_array = false;
    p->read.n++;
    return 1;
}

API int xl_bson_projection_leave(void *handle)
{
    BsonProjection *p = handle;
    if (!p->read.n) return -2;
    // In 2.5.10 BCON_EXTRACT_CTX expands to bcon_extract, which treats
    // the context as a key. Call the actual function. It returns void,
    // so reserve it for a pop we know is balanced.
    bcon_extract_ctx(p->input, &p->read, "}", (void *)NULL);
    return 1;
}

API bool xl_bson_projection_matches(void *handle, const char *key, unsigned int kind)
{
    BsonProjection *p = handle;
    if (!projection_literal(key))
        return projection_read(p, key, BCONE_SKIP((bson_type_t)kind), (void *)NULL);
    bson_iter_t it;
    return projection_find(p, key, &it) && bson_iter_type(&it) == (bson_type_t)kind;
}

API int xl_bson_projection_begin(void *handle, const char *key)
{
    BsonProjection *p = handle;
    // Reserve the type byte, terminated key and entire empty child up
    // front. libbson asserts instead of returning append failures.
    size_t extra = strlen(key) + 7;
    if (p->write.n >= BCON_STACK_MAX - 1 || extra > p->limit - p->size) return -1;
    BCON_APPEND_CTX(p->output, &p->write, BCON_UTF8(key), "{");
    p->size += (uint32_t)extra;
    return 1;
}

API int xl_bson_projection_end(void *handle)
{
    BsonProjection *p = handle;
    if (!p->write.n) return -2;
    BCON_APPEND_CTX(p->output, &p->write, "}");
    return 1;
}

API int xl_bson_projection_append(void *handle, const bson_t *fields)
{
    BsonProjection *p = handle;
    uint32_t extra = fields->len - 5;
    if (extra > p->limit - p->size) return -1;
    if (p->write.n) BCON_APPEND_CTX(p->output, &p->write, BCON(fields));
    else BCON_APPEND(p->output, BCON(fields));
    p->size += extra;
    return 1;
}

// Retain exact encodings for legacy BSON types. In particular, re-appending
// code or symbols as C strings could truncate an embedded zero byte.
static int projection_encoded(BsonProjection *p, const bson_iter_t *it, const char *name,
                              uint32_t data, uint32_t length, uint32_t extra)
{
    uint32_t encoded = BSON_UINT32_TO_LE(extra + 5);
    uint8_t *wire = bson_malloc(extra + 5);
    memcpy(wire, &encoded, 4);
    wire[4] = (uint8_t)bson_iter_type(it);
    memcpy(wire + 5, name, extra - length - 1);
    memcpy(wire + 4 + extra - length, it->raw + data, length);
    wire[4 + extra] = 0;
    bson_t field;
    bool ok = bson_init_static(&field, wire, extra + 5);
    int result = ok ? xl_bson_projection_append(p, &field) : -3;
    if (ok) bson_destroy(&field);
    bson_free(wire);
    return result;
}

API int xl_bson_projection_copy(void *handle, const char *key, const char *name, unsigned int kind)
{
    BsonProjection *p = handle;
    bson_iter_t it;
    if (!projection_find(p, key, &it)) return 0;
    bson_type_t type = bson_iter_type(&it);
    if (kind && type != (bson_type_t)kind) return 0;

    // Use the checked iterator's wire boundaries. A renamed key may be
    // longer than the original, including when the value takes no space.
    size_t data = bson_iter_offset(&it) + strlen(key) + 2;
    if (data > it.next_off || it.next_off >= it.len) return -3;
    uint32_t length = it.next_off - (uint32_t)data;
    size_t extra = strlen(name) + 2 + length;
    if (extra > p->limit - p->size) return -1;

    if (type == BSON_TYPE_CODE || type == BSON_TYPE_CODEWSCOPE || type == BSON_TYPE_SYMBOL ||
        type == BSON_TYPE_DBPOINTER || type == BSON_TYPE_REGEX)
        return projection_encoded(p, &it, name, (uint32_t)data, length, (uint32_t)extra);

    // A fixed call per shape keeps the C storage types checked by the SDK.
    // The source is immutable, so extraction and append see the same bytes.
#define READ_FIELD(...) do { if (!projection_read(p, key, __VA_ARGS__, (void *)NULL)) return -3; } while (0)
#define PUT_FIELD(...) projection_write(p, BCON_UTF8(name), __VA_ARGS__, (void *)NULL)
#define COPY_NUMBER(c_type, suffix) do { \
    c_type value; \
    READ_FIELD(BCONE_##suffix(value)); \
    PUT_FIELD(BCON_##suffix(value)); \
} while (0)
    if (projection_literal(key)) {
        PUT_FIELD(BCON_ITER(&it));
    } else switch (type) {
    case BSON_TYPE_INT32: COPY_NUMBER(int32_t, INT32); break;
    case BSON_TYPE_INT64: COPY_NUMBER(int64_t, INT64); break;
    case BSON_TYPE_DOUBLE: COPY_NUMBER(double, DOUBLE); break;
    case BSON_TYPE_BOOL: COPY_NUMBER(bool, BOOL); break;
    case BSON_TYPE_DATE_TIME: COPY_NUMBER(int64_t, DATE_TIME); break;
    case BSON_TYPE_OID: COPY_NUMBER(const bson_oid_t *, OID); break;
    case BSON_TYPE_DECIMAL128: {
        bson_decimal128_t decimal;
        if (!bson_iter_decimal128(&it, &decimal)) return -3;
        PUT_FIELD(BCON_DECIMAL128(&decimal));
        break;
    }
    case BSON_TYPE_BINARY: {
        bson_subtype_t subtype;
        const uint8_t *bytes;
        uint32_t count;
        READ_FIELD(BCONE_BIN(subtype, bytes, count));
        PUT_FIELD(BCON_BIN(subtype, bytes, count));
        break;
    }
    case BSON_TYPE_DOCUMENT: {
        bson_t child;
        READ_FIELD(BCONE_DOCUMENT(child));
        PUT_FIELD(BCON_DOCUMENT(&child));
        bson_destroy(&child);
        break;
    }
    case BSON_TYPE_UTF8: {
        const char *text;
        READ_FIELD(BCONE_UTF8(text));
        if (strlen(text) + 5 == length) PUT_FIELD(BCON_UTF8(text));
        else PUT_FIELD(BCON_ITER(&it));
        break;
    }
    default:
        PUT_FIELD(BCON_ITER(&it));
        break;
    }
#undef COPY_NUMBER
#undef PUT_FIELD
#undef READ_FIELD
    p->size += (uint32_t)extra;
    return 1;
}

API int xl_bson_projection_snapshot(void *handle, bson_t *result)
{
    BsonProjection *p = handle;
    if (p->read.n || p->write.n) return -2;
    if (p->output->len != p->size) return -3;
    return replace_contents(result, p->output) == 0 ? 1 : -3;
}
