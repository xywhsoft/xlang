#include "mongodb_internal.h"
#include "../include/mongodb_binding_abi.h"
#include <errno.h>
#include <limits.h>
#include <stdarg.h>
#include <string.h>

// BSON binary payloads may use a different byte order from the enclosing
// document. Copy unaligned input before passing a value to the SDK.
static bool mongo_binary_load(void *dest, size_t width, xbytesview data, int64_t offset)
{
    if (!data.Data || offset < 0 || (uint64_t)offset > data.Size ||
        width > data.Size - (size_t)offset) return false;
    memcpy(dest, (const unsigned char *)data.Data + (size_t)offset, width);
    return true;
}

API unsigned int xl_bson_read_u16(xbytesview data, int64_t offset, bool big_endian)
{
    uint16_t value;
    if (!mongo_binary_load(&value, sizeof(value), data, offset)) return 0;
    if (big_endian != (BSON_BYTE_ORDER == BSON_BIG_ENDIAN))
        return __bson_uint16_swap_slow(value);
    return value;
}

API unsigned int xl_bson_read_u32(xbytesview data, int64_t offset, bool big_endian)
{
    uint32_t value;
    if (!mongo_binary_load(&value, sizeof(value), data, offset)) return 0;
    if (big_endian != (BSON_BYTE_ORDER == BSON_BIG_ENDIAN))
        return __bson_uint32_swap_slow(value);
    return value;
}

API uint64_t xl_bson_read_u64(xbytesview data, int64_t offset, bool big_endian)
{
    uint64_t value;
    if (!mongo_binary_load(&value, sizeof(value), data, offset)) return 0;
    if (big_endian != (BSON_BYTE_ORDER == BSON_BIG_ENDIAN))
        return __bson_uint64_swap_slow(value);
    return value;
}

API float xl_bson_read_f32(xbytesview data, int64_t offset, bool big_endian)
{
    float value;
    if (!mongo_binary_load(&value, sizeof(value), data, offset)) return 0;
    if (big_endian != (BSON_BYTE_ORDER == BSON_BIG_ENDIAN))
        return __bson_float_swap_slow(value);
    return value;
}

API double xl_bson_read_f64(xbytesview data, int64_t offset, bool big_endian)
{
    double value;
    if (!mongo_binary_load(&value, sizeof(value), data, offset)) return 0;
    if (big_endian != (BSON_BYTE_ORDER == BSON_BIG_ENDIAN))
        return __bson_double_swap_slow(value);
    return value;
}

// The driver leaves end untouched for some invalid inputs and stops before
// the overflowing digit on ERANGE. Keep its offset even when it saturates.
API int xl_bson_ascii_integer(const char *text, int base, int64_t *value, int64_t *consumed)
{
    *value = *consumed = 0;
    if (!text || (base != 0 && (base < 2 || base > 36))) return -1;
    // libbson passes plain char to the C classification functions.
    for (const unsigned char *p = (const unsigned char *)text; *p; ++p)
        if (*p > 127) return -1;
    char *end = NULL;
    int saved = errno;
    int64_t parsed = bson_ascii_strtoll(text, &end, base);
    int error = errno;
    errno = saved;
    if (!end) return 1;
    *value = parsed;
    *consumed = (int64_t)(end - text);
    return error == ERANGE ? 2 : 0;
}

API bool xl_bson_is_space(int code)
{
    return bson_isspace(code);
}

API int xl_bson_oid_digit(int code)
{
    return code < 0 || code > 127 ? 0 : bson_oid_parse_hex_char((char)code);
}

API int64_t xl_bson_buffer_capacity(int64_t bytes)
{
    if (bytes < 0 || bytes > INT64_MAX / 2 + 1 || (uint64_t)bytes > SIZE_MAX / 2 + 1)
        return -1;
#if SIZE_MAX > UINT32_MAX && BSON_WORD_SIZE == 32
    // libbson 2.5.10 tests LP64, so its inline helper omits the final
    // 32-bit shift on Win64. Round whole 4 GiB chunks for larger inputs.
    if (bytes > UINT32_MAX) {
        size_t chunks = (((size_t)bytes - 1) >> 32) + 1;
        return (int64_t)(bson_next_power_of_two(chunks) << 32);
    }
#endif
    return (int64_t)bson_next_power_of_two((size_t)bytes);
}

API bool xl_bson_capacity_exact(unsigned int bytes)
{
    return bson_is_power_of_two(bytes);
}

// Keep byte truncation observable. A C string prefix need not end on a
// UTF-8 character boundary, so the binding copies the result as bytes.
API int64_t xl_bson_cstring_length(xbytesview data, int64_t limit)
{
    if (limit < 0 || (data.Size && !data.Data)) return -1;
    size_t n = (uint64_t)limit < data.Size ? (size_t)limit : data.Size;
    return n ? (int64_t)bson_strnlen((const char *)data.Data, n) : 0;
}

API int xl_bson_cstring_prefix(const char *text, int limit, void **out)
{
    *out = NULL;
    if (!text || limit < 0) return -1;
    size_t n = bson_strnlen(text, (size_t)limit);
    *out = bson_strndup(text, n);
    return *out ? (int)n : -2;
}

API int xl_bson_cstring_copy(const char *text, char *dest, size_t size)
{
    if (!text || size > INT_MAX || (size && !dest)) return -1;
    if (!size) return 0;
    bson_strncpy(dest, text, size);
    return (int)bson_strnlen(dest, size);
}

API int xl_bson_cstring_compare(const char *a, const char *b)
{
    return bson_strcasecmp(a, b);
}

static bool mongo_field_width(const char **cursor)
{
    unsigned value = 0;
    while (**cursor >= '0' && **cursor <= '9') {
        value = value * 10 + (unsigned)(**cursor - '0');
        if (value > 4096) return false;
        ++*cursor;
    }
    return true;
}

// Accept exactly one typed field. A literal percent is written as %%.
// No length modifiers, positional arguments or indirect widths.
static char mongo_format_field(const char *format)
{
    char field = 0;
    for (const char *p = format; *p; ++p) {
        if (*p != '%') continue;
        ++p;
        if (*p == '%') continue;
        if (field || !*p) return 0;
        bool sign = false, alternate = false, zero = false;
        while (*p && strchr("-+ #0", *p)) {
            sign |= *p == '+' || *p == ' ';
            alternate |= *p == '#';
            zero |= *p == '0';
            ++p;
        }
        if (!mongo_field_width(&p)) return 0;
        if (*p == '.') {
            ++p;
            if (!mongo_field_width(&p)) return 0;
        }
        if (!*p || !strchr("sdiuoxXfFeEgG", *p)) return 0;
        if ((sign && strchr("suoxX", *p)) || (alternate && strchr("sdiu", *p)) ||
            (zero && *p == 's')) return 0;
        field = *p;
    }
    return field;
}

static int mongo_format_alloc(void **out, const char *format, ...)
{
    char probe[1];
    va_list args;
    va_start(args, format);
    int needed = bson_vsnprintf(probe, sizeof(probe), format, args);
    va_end(args);
    if (needed < 0 || needed >= INT_MAX) return -2;
    va_start(args, format);
    *out = bson_strdupv_printf(format, args);
    va_end(args);
    return *out ? (int)strlen(*out) : -2;
}

static int mongo_format_value(const char *format, int kind, const char *text, int64_t integer,
                              double number, char *dest, size_t size, void **out)
{
    if (!format || !text || size > INT_MAX || (size && !dest)) return -1;
    // Leave room for the literal text, field width, numeric expansion and NUL.
    if (strlen(format) > 1048576 || strlen(text) > 16777216) return -1;
    char field = mongo_format_field(format);
    if (!field) return -1;
    char unused;
    if (!size) dest = &unused; // libbson requires a non-null pointer even at size zero.
#define FORMAT_VALUE(value) (out ? mongo_format_alloc(out, format, (value)) : \
                             bson_snprintf(dest, size, format, (value)))
    if (kind == 1 && field == 's') return FORMAT_VALUE(text);
    if (kind == 2 && strchr("di", field) && integer >= INT_MIN && integer <= INT_MAX)
        return FORMAT_VALUE((int)integer);
    if (kind == 2 && strchr("uoxX", field) && integer >= 0 && integer <= UINT_MAX)
        return FORMAT_VALUE((unsigned)integer);
    if (kind == 3 && strchr("fFeEgG", field)) return FORMAT_VALUE(number);
#undef FORMAT_VALUE
    return -1;
}

API int xl_bson_format_bytes(const char *format, int kind, const char *text, int64_t integer,
                             double number, void **out)
{
    *out = NULL;
    return mongo_format_value(format, kind, text, integer, number, NULL, 0, out);
}

API int xl_bson_format_into(const char *format, int kind, const char *text, int64_t integer,
                            double number, char *dest, size_t size)
{
    return mongo_format_value(format, kind, text, integer, number, dest, size, NULL);
}

API bool xl_bson_utf8_validate(xbytesview input, bool allow_null)
{
    return !input.Size || (input.Data && bson_utf8_validate((const char *)input.Data, input.Size, allow_null));
}

API void *xl_bson_utf8_escape(xbytesview input)
{
    if ((!input.Data && input.Size) || input.Size >= UINT32_MAX) return NULL;
    return bson_utf8_escape_for_json(input.Size ? (const char *)input.Data : "", (ssize_t)input.Size);
}

API void xl_bson_utf8_at(xbytesview input, int64_t index, int64_t *scalar, int64_t *next)
{
    *scalar = -1;
    *next = -1;
    if (!input.Data || index < 0 || (uint64_t)index >= input.Size || input.Size > INT64_MAX) return;
    const char *text = (const char *)input.Data + index;
    unsigned lead = (unsigned char)text[0];
    size_t width = lead < 0x80 ? 1 : (lead & 0xe0) == 0xc0 ? 2 :
                   (lead & 0xf0) == 0xe0 ? 3 : (lead & 0xf8) == 0xf0 ? 4 : 0;
    // The two cursor helpers assume a complete character. Validate just
    // that span so repeated calls over a label remain linear in its size.
    if (!width || width > input.Size - (size_t)index || !bson_utf8_validate(text, width, true)) return;
    *scalar = bson_utf8_get_char(text);
    *next = index + (bson_utf8_next_char(text) - text);
}

API xbytesview xl_bson_utf8_encode(int64_t code)
{
    // @c_result("bytes_view") copies these bytes before returning to xlang.
    static _Thread_local char scratch[6];
    if (code < 0 || code > 0x10ffff || (code >= 0xd800 && code <= 0xdfff)) return (xbytesview){0};
    uint32_t size = 0;
    bson_utf8_from_unichar((bson_unichar_t)code, scratch, &size);
    return (xbytesview){(const unsigned char *)scratch, size};
}

// Keep the driver timeval layout private. In 2.5.10 even append_time_t
// passes through a 32-bit long on Windows. Never silently wrap a date.
static bool bson_time_parts(int64_t seconds, int micros, int64_t *millis)
{
    if (micros < -999999 || micros > 999999 || (micros < 0 && seconds > 0)) return false;
    int fraction = micros / 1000;
    // A normalized pre-epoch timeval can have seconds just below MIN/1000.
    if (seconds < 0 && fraction > 0) {
        ++seconds;
        fraction -= 1000;
    }
    if (seconds < INT64_MIN / 1000 || seconds > INT64_MAX / 1000 ||
        (seconds == INT64_MIN / 1000 && fraction < INT64_MIN % 1000) ||
        (seconds == INT64_MAX / 1000 && fraction > INT64_MAX % 1000)) return false;
    *millis = seconds * 1000 + fraction;
    return true;
}

static bool bson_time_native(int64_t seconds, int micros)
{
    // Negative tv_usec is divided by an unsigned constant in the SDK.
    return micros >= 0 && seconds >= LONG_MIN && seconds <= LONG_MAX;
}

API bool xl_bson_append_time(bson_t *doc, const char *key, int64_t seconds, int micros)
{
    int64_t millis;
    if (!bson_time_parts(seconds, micros, &millis)) return false;
    if (!bson_time_native(seconds, micros))
        return bson_append_date_time(doc, key, -1, millis);
    if (!micros) return bson_append_time_t(doc, key, -1, (time_t)seconds);
    struct timeval value = {(long)seconds, micros};
    return bson_append_timeval(doc, key, -1, &value);
}

API bool xl_bson_push_time(bson_array_builder_t *builder, int64_t seconds, int micros)
{
    int64_t millis;
    if (!bson_time_parts(seconds, micros, &millis)) return false;
    if (!bson_time_native(seconds, micros))
        return bson_array_builder_append_date_time(builder, millis);
    if (!micros) return bson_array_builder_append_time_t(builder, (time_t)seconds);
    struct timeval value = {(long)seconds, micros};
    return bson_array_builder_append_timeval(builder, &value);
}

API int64_t xl_bson_unix_seconds(const bson_iter_t *iter)
{
    return (int64_t)bson_iter_time_t(iter);
}

API void xl_bson_timeval(const bson_iter_t *iter, int64_t *seconds, int *micros)
{
    int64_t value = bson_iter_date_time(iter);
    if (value / 1000 < LONG_MIN || value / 1000 > LONG_MAX) {
        *seconds = value / 1000;
        *micros = (int)(value % 1000) * 1000;
        return;
    }
    struct timeval tv;
    bson_iter_timeval(iter, &tv);
    *seconds = tv.tv_sec;
    *micros = (int)tv.tv_usec;
}

API bson_t *xl_bson_parse(const char *json, size_t size)
{
    if (size > INT_MAX || memchr(json, 0, size)) return NULL;
    return bson_new_from_json((const uint8_t *)json, (ssize_t)size, NULL);
}

API bson_t *xl_bson_decode(xbytesview bytes)
{
    if (!bytes.Data || bytes.Size < 5 || bytes.Size > INT_MAX) return NULL;
    bson_t view;
    if (!bson_init_static(&view, bytes.Data, bytes.Size)) return NULL;
    bool ok = bson_validate(&view, BSON_VALIDATE_UTF8 | BSON_VALIDATE_UTF8_ALLOW_NULL, NULL);
    bson_t *copy = ok ? bson_copy(&view) : NULL;
    bson_destroy(&view);
    return copy;
}

// Take a snapshot or validate a separate source before growing the target.
// reserve_buffer changes the logical length, so nothing fallible may run
// between a successful reservation and the copy of the complete document.
static int replace_contents(bson_t *target, const bson_t *source)
{
    const uint8_t *data = bson_get_data(source);
    uint8_t *buffer = bson_reserve_buffer(target, source->len);
    if (!buffer) return -3;
    memmove(buffer, data, source->len);
    return 0;
}

static int replace_error(const bson_error_t *error, unsigned int *domain, unsigned int *code, void **message)
{
    *domain = error->domain;
    *code = error->code;
    *message = bson_strdup(error->message);
    return *message ? 2 : -2;
}

API int xl_bson_replace_json(bson_t *target, const char *json, size_t size,
                             unsigned int *domain, unsigned int *code, void **message)
{
    *domain = *code = 0;
    *message = NULL;
    if (!target || !json || size > INT_MAX || memchr(json, 0, size)) return -4;
    bson_t staged;
    bson_error_t error = {0};
    // libbson destroys the temporary document on a failed parse.
    if (!bson_init_from_json(&staged, json, (ssize_t)size, &error))
        return replace_error(&error, domain, code, message);
    int result = replace_contents(target, &staged);
    bson_destroy(&staged);
    return result;
}

API int xl_bson_replace_bytes(bson_t *target, xbytesview bytes, unsigned int *domain,
                              unsigned int *code, void **message)
{
    *domain = *code = 0;
    *message = NULL;
    bson_t view;
    if (!target || !bytes.Data || bytes.Size < 5 || bytes.Size > INT_MAX ||
        !bson_init_static(&view, bytes.Data, bytes.Size)) return -1;
    bson_error_t error = {0};
    bool ok = bson_validate_with_error(&view, BSON_VALIDATE_UTF8 | BSON_VALIDATE_UTF8_ALLOW_NULL, &error);
    int result = ok ? replace_contents(target, &view) : replace_error(&error, domain, code, message);
    bson_destroy(&view);
    return result;
}

API int xl_bson_copy_to(const bson_t *source, bson_t *target)
{
    if (!source || !target) return -3;
    if (source == target) return 0;
    bson_t staged;
    bson_copy_to(source, &staged);
    int result = replace_contents(target, &staged);
    bson_destroy(&staged);
    return result;
}

// bson_new_from_buffer keeps the addresses of both fields, even when
// the caller later replaces the byte allocation. Never move this owner.
typedef struct {
    uint8_t *bytes;
    size_t capacity;
    bson_t *document;
} MongoBsonStorage;

API void xl_bson_storage_destroy(void *handle)
{
    MongoBsonStorage *storage = handle;
    if (!storage) return;
    if (storage->document) bson_destroy(storage->document);
    free(storage->bytes);
    free(storage);
}

API void *xl_bson_storage_new(int capacity)
{
    if (capacity < 5) return NULL;
    MongoBsonStorage *storage = calloc(1, sizeof(*storage));
    if (!storage) return NULL;
    storage->capacity = (size_t)capacity;
    storage->bytes = calloc(storage->capacity, 1);
    if (storage->bytes) {
        storage->bytes[0] = 5; // Empty document, little-endian length and terminator.
        storage->document = bson_new_from_buffer(&storage->bytes, &storage->capacity, NULL, NULL);
    }
    if (storage->document) return storage;
    xl_bson_storage_destroy(storage);
    return NULL;
}

API int xl_bson_storage_capacity(void *handle)
{
    return (int)((MongoBsonStorage *)handle)->capacity;
}

API int xl_bson_storage_used(void *handle)
{
    return (int)((MongoBsonStorage *)handle)->document->len;
}

API int64_t xl_bson_storage_required(void *handle, const bson_t *fields)
{
    return (int64_t)xl_bson_storage_used(handle) + fields->len - 5;
}

static bool storage_resize(MongoBsonStorage *storage, size_t capacity)
{
    if (capacity < storage->document->len) return false;
    if (capacity == storage->capacity) return true;
    // The pinned driver assumes its reallocator always succeeds. Allocate
    // first, then publish the replacement only after a successful copy.
    uint8_t *next = calloc(capacity, 1);
    if (!next) return false;
    memcpy(next, storage->bytes, storage->document->len);
    free(storage->bytes);
    storage->bytes = next;
    storage->capacity = capacity;
    return true;
}

API bool xl_bson_storage_reserve(void *handle, int capacity)
{
    MongoBsonStorage *storage = handle;
    if (!storage || capacity < 5) return false;
    return (size_t)capacity <= storage->capacity || storage_resize(storage, (size_t)capacity);
}

API bool xl_bson_storage_trim(void *handle, int minimum)
{
    MongoBsonStorage *storage = handle;
    if (!storage || minimum < 5) return false;
    if ((size_t)minimum >= storage->capacity) return true;
    size_t wanted = storage->document->len;
    if (wanted < (size_t)minimum) wanted = (size_t)minimum;
    return storage_resize(storage, wanted);
}

API bool xl_bson_storage_append(void *handle, const bson_t *fields)
{
    MongoBsonStorage *storage = handle;
    if (!storage || !fields || fields == storage->document ||
        xl_bson_storage_required(storage, fields) > (int64_t)storage->capacity) return false;
    return bson_concat(storage->document, fields);
}

API void xl_bson_storage_clear(void *handle)
{
    bson_reinit(((MongoBsonStorage *)handle)->document);
}

API int xl_bson_storage_copy(void *handle, bson_t *out)
{
    return replace_contents(out, ((MongoBsonStorage *)handle)->document);
}

API xbytesview xl_bson_storage_wire(void *handle)
{
    MongoBsonStorage *storage = handle;
    return (xbytesview){storage->bytes, storage->document->len};
}

// Match libbson's literal, case-sensitive top-level exclusions. The key
// list is an independent BSON document, never a caller-supplied va_list.
static void copy_excluding(const bson_t *source, bson_t *output, const char *first, ...)
{
    va_list args;
    va_start(args, first);
    bson_copy_to_excluding_noinit_va(source, output, first, args);
    va_end(args);
}

API bson_t *xl_bson_copy_excluding(const bson_t *source, const bson_t *keys)
{
    if (!source) return NULL;
    if (!keys || bson_empty(keys)) return bson_copy(source);
    bson_iter_t names;
    if (!bson_iter_init(&names, keys) || !bson_iter_next(&names)) return NULL;
    const char *first = bson_iter_key(&names);
    // A projection may drop the largest field. Bound the initial reserve.
    bson_t *output = bson_sized_new(source->len < 4096 ? source->len : 4096);
    if (!output) return NULL;
    if (!bson_iter_next(&names)) {
        bson_copy_to_excluding_noinit(source, output, first, (const char *)NULL);
        return output;
    }
    const char *second = bson_iter_key(&names);
    if (!bson_iter_next(&names)) {
        copy_excluding(source, output, first, second, (const char *)NULL);
        return output;
    }
    // C varargs cannot accept a dynamic list. Filter in source order and
    // preserve duplicate fields, binary subtypes and nested documents.
    bson_iter_t item;
    if (!bson_iter_init_from_data(&item, bson_get_data(source), source->len)) goto fail;
    while (bson_iter_next(&item)) {
        bson_iter_t match;
        if (bson_iter_init_find_w_len(&match, keys, bson_iter_key(&item), (int)bson_iter_key_len(&item)))
            continue;
        if (!bson_append_iter(output, NULL, 0, &item)) goto fail;
    }
    return output;

fail:
    bson_destroy(output);
    return NULL;
}

API xbytesview xl_bson_wire(const bson_t *doc)
{
    return (xbytesview){bson_get_data(doc), doc->len};
}

API int xl_bson_take_wire(bson_t *doc, void **wire, unsigned int *size)
{
    if (!wire || !size) return 0;
    *wire = NULL;
    *size = 0;
    if (!doc) return 0;
    uint32_t length = 0;
    *wire = bson_destroy_with_steal(doc, true, &length);
    if (!*wire) return 0;
    *size = length;
    return 1;
}

API void *xl_bson_json(const bson_t *doc, bool relaxed)
{
    return relaxed ? bson_as_relaxed_extended_json(doc, NULL) : bson_as_canonical_extended_json(doc, NULL);
}

API bool xl_mongo_error_has_label(const bson_t *reply, const char *label)
{
    return reply && label && mongoc_error_has_label(reply, label);
}

API void *xl_bson_json_options(const bson_t *doc, unsigned int mode, int limit, bool array)
{
    if (!doc || mode > BSON_JSON_MODE_RELAXED || limit < BSON_MAX_LEN_UNLIMITED) return NULL;
    if (limit == BSON_MAX_LEN_UNLIMITED) {
        switch (mode) {
        case BSON_JSON_MODE_LEGACY:
            return array ? bson_array_as_legacy_extended_json(doc, NULL) : bson_as_legacy_extended_json(doc, NULL);
        case BSON_JSON_MODE_RELAXED:
            return array ? bson_array_as_relaxed_extended_json(doc, NULL) : bson_as_relaxed_extended_json(doc, NULL);
        case BSON_JSON_MODE_CANONICAL:
            return array ? bson_array_as_canonical_extended_json(doc, NULL) : bson_as_canonical_extended_json(doc, NULL);
        }
    }
    bson_json_opts_t *opts = bson_json_opts_new((bson_json_mode_t)mode, limit);
    if (!opts) return NULL;
    bson_json_opts_set_outermost_array(opts, array);
    char *json = bson_as_json_with_opts(doc, NULL, opts);
    bson_json_opts_destroy(opts);
    return json;
}

// Return a copy of the diagnostic. Neither the caller's bytes nor the
// validator's stack-allocated error structure escape this call.
API int xl_bson_validate_document(const bson_t *doc, unsigned int flags, unsigned int *domain,
                                  unsigned int *code, unsigned int *offset, void **message)
{
    *domain = *code = *offset = 0;
    *message = NULL;
    if (!doc) return -1;
    bson_error_t error = {0};
    size_t pos = 0;
    if (bson_validate_with_error_and_offset(doc, (bson_validate_flags_t)flags, &pos, &error)) return 0;
    *domain = error.domain;
    *code = error.code;
    *offset = (unsigned int)pos;
    *message = bson_strdup(error.message);
    return *message ? 1 : -2;
}

API int xl_bson_validate_bytes(xbytesview bytes, unsigned int flags, unsigned int *domain,
                               unsigned int *code, unsigned int *offset, void **message)
{
    bson_t view;
    if (!bytes.Data || bytes.Size < 5 || bytes.Size > INT_MAX ||
        !bson_init_static(&view, bytes.Data, bytes.Size)) {
        *domain = *code = *offset = 0;
        *message = NULL;
        return -1;
    }
    int rc = xl_bson_validate_document(&view, flags, domain, code, offset, message);
    bson_destroy(&view);
    return rc;
}

API bool xl_bson_append_utf8(bson_t *doc, const char *key, const char *value, size_t size)
{
    return size <= INT_MAX && bson_utf8_validate(value, size, true) &&
           bson_append_utf8(doc, key, -1, value, (int)size);
}

API bool xl_bson_append_binary(bson_t *doc, const char *key, unsigned int subtype, xbytesview bytes)
{
    return subtype <= UINT8_MAX && bytes.Size <= INT_MAX &&
           bson_append_binary(doc, key, -1, (bson_subtype_t)subtype, bytes.Data, (uint32_t)bytes.Size);
}

typedef struct {
    bson_oid_t value;
    char hex[25];
} XlObjectId;

static XlObjectId *save_oid(const bson_oid_t *value)
{
    XlObjectId *id = calloc(1, sizeof(*id));
    if (id) {
        bson_oid_copy(value, &id->value);
        bson_oid_to_string(&id->value, id->hex);
    }
    return id;
}

// Keep the original order and determine once whether binary search is legal.
// The inline SDK accessors only see complete, validated bson_oid_t values.
typedef struct {
    size_t count;
    bool sorted;
    bson_oid_t values[];
} XlIdList;

// 1 success, 0 invalid payload, -1 allocation failure.
API int xl_bson_ids_new(xbytesview data, bool hex, void **output)
{
    if (!output) return 0;
    *output = NULL;
    const size_t width = hex ? 24 : sizeof(bson_oid_t);
    if ((!data.Data && data.Size) || data.Size > INT64_MAX || data.Size % width) return 0;
    const size_t count = data.Size / width;
    if (count > (SIZE_MAX - sizeof(XlIdList)) / sizeof(bson_oid_t)) return 0;
    XlIdList *ids = calloc(1, sizeof(*ids) + count * sizeof(bson_oid_t));
    if (!ids) return -1;
    ids->count = count;
    ids->sorted = true;
    for (size_t i = 0; i < count; ++i) {
        const uint8_t *p = (const uint8_t *)data.Data + i * width;
        if (hex) {
            if (!bson_oid_is_valid((const char *)p, width)) {
                free(ids);
                return 0;
            }
            bson_oid_init_from_string_unsafe(&ids->values[i], (const char *)p);
        } else {
            bson_oid_init_from_data(&ids->values[i], p);
        }
        if (i && ids->sorted && bson_oid_compare_unsafe(&ids->values[i - 1], &ids->values[i]) > 0)
            ids->sorted = false;
    }
    *output = ids;
    return 1;
}

API void xl_bson_ids_close(void *list) { free(list); }

API int64_t xl_bson_ids_length(void *list)
{
    return list ? (int64_t)((XlIdList *)list)->count : -1;
}

API bool xl_bson_ids_sorted(void *list)
{
    return list && ((XlIdList *)list)->sorted;
}

API xbytesview xl_bson_ids_bytes(void *list)
{
    XlIdList *ids = list;
    if (!ids) return (xbytesview){NULL, 0};
    // A null view signals an error to a non-nullable xlang bytes result.
    if (!ids->count) return (xbytesview){(const uint8_t *)"", 0};
    return (xbytesview){(const uint8_t *)ids->values, ids->count * sizeof(bson_oid_t)};
}

static const bson_oid_t *id_at(const XlIdList *ids, int64_t index)
{
    if (!ids || index < 0 || (uint64_t)index >= ids->count) return NULL;
    return &ids->values[index];
}

API void *xl_bson_ids_at(void *list, int64_t index)
{
    const bson_oid_t *value = id_at(list, index);
    if (!value) return NULL;
    XlObjectId *result = calloc(1, sizeof(*result));
    if (result) {
        bson_oid_copy_unsafe(value, &result->value);
        bson_oid_to_string(&result->value, result->hex);
    }
    return result;
}

API int64_t xl_bson_ids_time(void *list, int64_t index)
{
    const bson_oid_t *value = id_at(list, index);
    return value ? (int64_t)bson_oid_get_time_t_unsafe(value) : -1;
}

API unsigned int xl_bson_ids_hash(void *list, int64_t index)
{
    const bson_oid_t *value = id_at(list, index);
    return value ? bson_oid_hash_unsafe(value) : 0;
}

API int64_t xl_bson_ids_lower_bound(void *list, void *key)
{
    const XlIdList *ids = list;
    if (!ids || !key || !ids->sorted) return -1;
    const bson_oid_t *needle = &((XlObjectId *)key)->value;
    size_t first = 0, end = ids->count;
    while (first < end) {
        size_t mid = first + (end - first) / 2;
        if (bson_oid_compare_unsafe(&ids->values[mid], needle) < 0) first = mid + 1;
        else end = mid;
    }
    return (int64_t)first;
}

API int64_t xl_bson_ids_find(void *list, void *key)
{
    const XlIdList *ids = list;
    if (!ids || !key) return -1;
    const bson_oid_t *needle = &((XlObjectId *)key)->value;
    if (ids->sorted) {
        size_t i = (size_t)xl_bson_ids_lower_bound(list, key);
        return i < ids->count && bson_oid_equal_unsafe(&ids->values[i], needle) ? (int64_t)i : -1;
    }
    for (size_t i = 0; i < ids->count; ++i)
        if (bson_oid_equal_unsafe(&ids->values[i], needle)) return (int64_t)i;
    return -1;
}

API void *xl_bson_context_new(unsigned int flags)
{
    if (flags > 15 || !mongo_initialize()) return NULL;
    return bson_context_new((bson_context_flags_t)flags);
}

API void xl_bson_context_close(void *context)
{
    if (context) bson_context_destroy(context);
}

API void *xl_bson_id_generate(void *context)
{
    if (!mongo_initialize()) return NULL;
    bson_oid_t value;
    // The process default belongs to libbson. Never pass it to context_close.
    bson_oid_init(&value, context ? (bson_context_t *)context : bson_context_get_default());
    return save_oid(&value);
}

API bool xl_bson_id_valid(xbytesview hex)
{
    return hex.Size == 24 && hex.Data && bson_oid_is_valid((const char *)hex.Data, hex.Size);
}

API void *xl_bson_id_parse(const char *hex)
{
    if (!hex || !bson_oid_is_valid(hex, strlen(hex))) return NULL;
    bson_oid_t value;
    bson_oid_init_from_string(&value, hex);
    return save_oid(&value);
}

API void *xl_bson_id_from_bytes(xbytesview data)
{
    if (!data.Data || data.Size != sizeof(bson_oid_t)) return NULL;
    bson_oid_t value;
    bson_oid_init_from_data(&value, data.Data);
    return save_oid(&value);
}

API void *xl_bson_id_copy(void *id)
{
    return save_oid(&((XlObjectId *)id)->value);
}

API void xl_bson_id_close(void *id) { free(id); }

API const char *xl_bson_id_hex(void *id) { return ((XlObjectId *)id)->hex; }

API xbytesview xl_bson_id_bytes(void *id)
{
    return (xbytesview){((XlObjectId *)id)->value.bytes, sizeof(bson_oid_t)};
}

API int xl_bson_id_compare(void *left, void *right)
{
    return bson_oid_compare(&((XlObjectId *)left)->value, &((XlObjectId *)right)->value);
}

API bool xl_bson_id_equal(void *left, void *right)
{
    return bson_oid_equal(&((XlObjectId *)left)->value, &((XlObjectId *)right)->value);
}

API int64_t xl_bson_id_time(void *id)
{
    return (int64_t)bson_oid_get_time_t(&((XlObjectId *)id)->value);
}

API unsigned int xl_bson_id_hash(void *id)
{
    return bson_oid_hash(&((XlObjectId *)id)->value);
}

API bool xl_bson_id_append(bson_t *doc, const char *key, void *id)
{
    return bson_append_oid(doc, key, -1, &((XlObjectId *)id)->value);
}

API void *xl_bson_id_read(bson_iter_t *iter)
{
    return BSON_ITER_HOLDS_OID(iter) ? save_oid(bson_iter_oid(iter)) : NULL;
}

API void xl_bson_id_overwrite(bson_iter_t *iter, void *id)
{
    bson_iter_overwrite_oid(iter, &((XlObjectId *)id)->value);
}

API bool xl_bson_append_oid(bson_t *doc, const char *key, const char *text)
{
    bson_oid_t oid;
    if (!*text) {
        if (!mongo_initialize()) return false;
        bson_oid_init(&oid, NULL);
    } else {
        if (!bson_oid_is_valid(text, strlen(text))) return false;
        bson_oid_init_from_string(&oid, text);
    }
    return bson_append_oid(doc, key, -1, &oid);
}

// Only the selected bytes need to be UTF-8. A zero inside the span
// would terminate the SDK's key comparison or decimal parser early.
static int text_span(xbytesview buffer, int64_t offset, int64_t length, const char **text)
{
    if ((buffer.Size && !buffer.Data) || offset < 0 || (uint64_t)offset > buffer.Size || length < -1)
        return -1;
    size_t available = buffer.Size - (size_t)offset;
    if (length >= 0 && (uint64_t)length > available) return -1;
    size_t size = length == -1 ? available : (size_t)length;
    if (size > INT_MAX) return -1;
    const char *start = size ? (const char *)buffer.Data + offset : "";
    if (memchr(start, 0, size) || !bson_utf8_validate(start, size, false)) return -1;
    *text = start;
    return (int)size;
}

API int xl_bson_decimal_span(bson_t *doc, bson_array_builder_t *array, const char *key,
                             xbytesview buffer, int64_t offset, int64_t length)
{
    if ((doc != NULL) == (array != NULL) || (doc && !key)) return -1;
    const char *start;
    int size = text_span(buffer, offset, length, &start);
    if (size <= 0) return -1;
    // The pinned parser still examines the next character and scans
    // exponents and special values as C strings. Isolate the requested span.
    char local[128];
    char *text = (size_t)size < sizeof local ? local : malloc((size_t)size + 1);
    if (!text) return -2;
    memcpy(text, start, (size_t)size);
    text[size] = '\0';
    bson_decimal128_t value;
    bool parsed = bson_decimal128_from_string_w_len(text, size, &value);
    if (text != local) free(text);
    if (!parsed) return -1;
    return doc ? bson_append_decimal128(doc, key, -1, &value)
               : bson_array_builder_append_decimal128(array, &value);
}

API int xl_bson_regex_span(bson_t *doc, bson_array_builder_t *array, const char *key,
                           xbytesview buffer, int64_t offset, int64_t length, const char *options)
{
    if ((doc != NULL) == (array != NULL) || (doc && !key)) return -1;
    const char *start;
    int size = text_span(buffer, offset, length, &start);
    if (size < 0) return -1;
    return doc ? bson_append_regex_w_len(doc, key, -1, start, size, options)
               : bson_array_builder_append_regex_w_len(array, start, size, options);
}

API bool xl_bson_append_decimal(bson_t *doc, const char *key, const char *value)
{
    bson_decimal128_t decimal;
    return bson_decimal128_from_string(value, &decimal) && bson_append_decimal128(doc, key, -1, &decimal);
}

API bool xl_bson_append_dbpointer(bson_t *doc, const char *key, const char *collection, const char *text)
{
    bson_oid_t oid;
    if (!bson_oid_is_valid(text, strlen(text))) return false;
    bson_oid_init_from_string(&oid, text);
    return bson_append_dbpointer(doc, key, -1, collection, &oid);
}

API bool xl_bson_append_symbol(bson_t *doc, const char *key, const char *text, size_t size)
{
    return size <= INT_MAX && bson_utf8_validate(text, size, true) &&
           bson_append_symbol(doc, key, -1, text, (int)size);
}

static bool array_indexes(const bson_t *array)
{
    bson_iter_t iter;
    if (!bson_iter_init(&iter, array)) return false;
    uint32_t i = 0;
    while (bson_iter_next(&iter)) {
        char buf[16];
        const char *index;
        bson_uint32_to_string(i++, &index, buf, sizeof(buf));
        if (strcmp(index, bson_iter_key(&iter)) != 0) return false;
    }
    return true;
}

static bool extract_field(bson_t *source, const char *key, bson_iter_t *found)
{
    // libbson treats every string starting with a delimiter as syntax,
    // including keys such as "[rack". Never pass those to its varargs parser.
    if (key[0] && strchr("{}[]", key[0])) return bson_iter_init_find(found, source, key);
    return bcon_extract(source, key, BCONE_ITER(*found), (void *)NULL);
}

#include "mongodb_projection.inc"

// Match by BSON type, not by example value. A dry run first sizes the complete
// result. Copy scalar encodings verbatim, including explicit lengths, subtypes
// and embedded zeros. Only container lengths and terminators need rebuilding.
static int extract_shape(bson_t *source, const bson_t *shape, bool array, unsigned depth,
                         uint8_t *output, uint32_t capacity, uint32_t *written)
{
    if (depth >= BCON_STACK_MAX || capacity < 5) return -1;
    bson_iter_t spec, item;
    if (!bson_iter_init(&spec, shape)) return -2;
    if (array && (!array_indexes(shape) || !bson_iter_init(&item, source))) return 0;
    uint32_t size = 5;
    while (bson_iter_next(&spec)) {
        const char *key = bson_iter_key(&spec);
        if (array) {
            if (!bson_iter_next(&item) || strcmp(bson_iter_key(&item), key)) return 0;
        } else if (!extract_field(source, key, &item)) {
            return 0;
        }
        bson_type_t type = bson_iter_type(&spec);
        if (type != bson_iter_type(&item)) return 0;
        bool nested = type == BSON_TYPE_DOCUMENT || type == BSON_TYPE_ARRAY;
        uint32_t begin = bson_iter_offset(&item);
        uint32_t end = nested ? item.d1 : item.next_off;
        if (begin >= end || end >= item.len) return -2;
        if (end - begin > capacity - size) return -1;
        if (output) memcpy(output + size - 1, item.raw + begin, end - begin);
        size += end - begin;
        if (!nested) continue;

        bson_t value, pattern;
        uint32_t length, child_size;
        const uint8_t *data;
        bool list = type == BSON_TYPE_ARRAY;
        if (list) bson_iter_array(&item, &length, &data);
        else bson_iter_document(&item, &length, &data);
        if (!bson_init_static(&value, data, length)) return -2;
        if (list) bson_iter_array(&spec, &length, &data);
        else bson_iter_document(&spec, &length, &data);
        if (!bson_init_static(&pattern, data, length)) {
            bson_destroy(&value);
            return -2;
        }
        int result = extract_shape(&value, &pattern, list, depth + 1,
                                   output ? output + size - 1 : NULL, capacity - size, &child_size);
        bson_destroy(&pattern);
        bson_destroy(&value);
        if (result != 1) return result;
        size += child_size;
    }
    if (output) {
        uint32_t encoded = BSON_UINT32_TO_LE(size);
        memcpy(output, &encoded, sizeof(encoded));
        output[size - 1] = 0;
    }
    *written = size;
    return 1;
}

API int xl_bson_extract(bson_t *source, const bson_t *shape, bson_t *target, unsigned int limit)
{
    if (!source || !shape || !target || target == source || target == shape || limit > INT_MAX) return -2;
    uint32_t size, written;
    int result = extract_shape(source, shape, false, 0, NULL, limit, &size);
    if (result != 1) return result;
    uint8_t *output = bson_reserve_buffer(target, size);
    if (!output) return -2;
    // The target is a fresh private document, never observed after failure.
    if (extract_shape(source, shape, false, 0, output, size, &written) != 1 || size != written)
        return -2;
    return 1;
}

API bool xl_bson_append_array(bson_t *doc, const char *key, const bson_t *array)
{
    return array_indexes(array) && bson_append_array(doc, key, -1, array);
}

API bool xl_bson_push_array(bson_array_builder_t *builder, const bson_t *array)
{
    return array_indexes(array) && bson_array_builder_append_array(builder, array);
}

API bool xl_bson_push_binary(bson_array_builder_t *builder, unsigned int subtype, xbytesview bytes)
{
    return subtype <= UINT8_MAX && bytes.Size <= INT_MAX &&
           bson_array_builder_append_binary(builder, (bson_subtype_t)subtype, bytes.Data, (uint32_t)bytes.Size);
}

API bool xl_bson_push_utf8(bson_array_builder_t *builder, const char *text, size_t size)
{
    return size <= INT_MAX && bson_utf8_validate(text, size, true) &&
           bson_array_builder_append_utf8(builder, text, (int)size);
}

API bool xl_bson_push_symbol(bson_array_builder_t *builder, const char *text, size_t size)
{
    return size <= INT_MAX && bson_utf8_validate(text, size, true) &&
           bson_array_builder_append_symbol(builder, text, (int)size);
}

API bool xl_bson_push_oid(bson_array_builder_t *builder, void *id)
{
    return id && bson_array_builder_append_oid(builder, &((XlObjectId *)id)->value);
}

API bool xl_bson_push_pointer(bson_array_builder_t *builder, const char *collection, void *id)
{
    return id && bson_array_builder_append_dbpointer(builder, collection, &((XlObjectId *)id)->value);
}

API bool xl_bson_push_decimal(bson_array_builder_t *builder, const char *value)
{
    bson_decimal128_t decimal;
    return bson_decimal128_from_string(value, &decimal) &&
           bson_array_builder_append_decimal128(builder, &decimal);
}

static bool publish_array_element(bson_array_builder_t *builder, bson_array_builder_t *one)
{
    bson_t result;
    if (!bson_array_builder_build(one, &result)) return false;
    bson_iter_t iter;
    bool ok = bson_iter_init(&iter, &result) && bson_iter_next(&iter) &&
              bson_array_builder_append_value(builder, bson_iter_value(&iter));
    bson_destroy(&result);
    return ok;
}

typedef struct {
    uint8_t *bytes;
    uint32_t left;
    bool failed;
} XlBsonDestination;

API bool xl_bson_binary_chunk(void *handle, xbytesview chunk)
{
    XlBsonDestination *out = handle;
    if (!out || out->failed) return false;
    if (chunk.Size > out->left || (chunk.Size && !chunk.Data)) {
        out->failed = true;
        return false;
    }
    if (chunk.Size) {
        memcpy(out->bytes, chunk.Data, chunk.Size);
        out->bytes += chunk.Size;
        out->left -= (uint32_t)chunk.Size;
    }
    return true;
}

/* Only a complete, accepted value may leave the temporary BSON. In
 * particular, never iterate or publish an incompletely filled allocation. */
API bool xl_bson_write_binary(bson_t *doc, bson_array_builder_t *builder, const char *key,
                              unsigned int subtype, unsigned int length, XlBsonVisitor fill, void *user)
{
    if (!fill || (doc != NULL) == (builder != NULL) || (doc && !key) || subtype > UINT8_MAX)
        return false;
    // Type, trailing key NUL, length, subtype and the deprecated inner length.
    size_t overhead = 7u + (subtype == BSON_SUBTYPE_BINARY_DEPRECATED ? 4u : 0u);
    size_t key_size = doc ? strlen(key) : 1u;
    if (key_size > INT_MAX || overhead + key_size + (doc ? doc->len : 5u) + length > INT_MAX)
        return false;
    XlBsonDestination out = {.left = length};
    if (doc) {
        bson_t field = BSON_INITIALIZER;
        bool ok = bson_append_binary_uninit(&field, key, (int)key_size, (bson_subtype_t)subtype,
                                            &out.bytes, length) &&
                  fill(user, &out) == 1 && !out.failed && !out.left && bson_concat(doc, &field);
        bson_destroy(&field);
        return ok;
    }

    bson_array_builder_t *one = bson_array_builder_new();
    if (!one) return false;
    bool ok = bson_array_builder_append_binary_uninit(one, (bson_subtype_t)subtype, &out.bytes, length) &&
              fill(user, &out) == 1 && !out.failed && !out.left;
    if (ok) ok = publish_array_element(builder, one);
    bson_array_builder_destroy(one);
    return ok;
}

// A stack-owned draft never aliases the destination, even if the writer
// appends enough data for the SDK to replace the inline buffer.
API int xl_bson_append_fields(bson_t *doc, XlBsonVisitor write, void *user)
{
    if (!doc || !write) return -1;
    bson_t draft;
    bson_init(&draft);
    int decision = write(user, &draft);
    int status = 0;
    if (decision != 0)
        status = decision == 1 && bson_concat(doc, &draft) ? 1 : -1;
    bson_destroy(&draft);
    return status;
}

// Preserve explicit numeric keys until the callback returns. Only publish
// a complete, ordered array. A failed element must not advance a builder.
API bool xl_bson_write_indexed(bson_t *doc, bson_array_builder_t *builder, const char *key,
                               XlBsonVisitor write, void *user)
{
    if (!write || (doc != NULL) == (builder != NULL) || (doc && !key)) return false;
    bson_t field = BSON_INITIALIZER;
    bson_t child;
    bool ok = bson_append_array_unsafe_begin(&field, doc ? key : "0", -1, &child);
    if (ok) {
        bool accepted = write(user, &child) == 1 && array_indexes(&child);
        // Always finish a started child before disposing of its parent.
        ok = bson_append_array_end(&field, &child) && accepted;
    }
    if (ok && doc) {
        ok = bson_concat(doc, &field);
    } else if (ok) {
        bson_iter_t iter;
        ok = bson_iter_init(&iter, &field) && bson_iter_next(&iter) &&
             bson_array_builder_append_iter(builder, &iter);
    }
    bson_destroy(&field);
    return ok;
}

/* A callback only borrows the active child. Finish it even on cancellation
 * and publish the single completed field or element only on success. */
API bool xl_bson_write_child(bson_t *doc, bson_array_builder_t *builder, const char *key,
                             bool array, XlBsonVisitor write, void *user)
{
    if (!write || (doc != NULL) == (builder != NULL) || (doc && !key)) return false;
    bson_t child;
    bson_array_builder_t *items = NULL;
    bool ok = false;
    if (doc) {
        bson_t field = BSON_INITIALIZER;
        if (array) {
            if (bson_append_array_builder_begin(&field, key, -1, &items)) {
                int accepted = write(user, items);
                ok = bson_append_array_builder_end(&field, items) && accepted == 1;
            }
        } else if (bson_append_document_begin(&field, key, -1, &child)) {
            int accepted = write(user, &child);
            ok = bson_append_document_end(&field, &child) && accepted == 1;
        }
        if (ok) ok = bson_concat(doc, &field);
        bson_destroy(&field);
        return ok;
    }

    bson_array_builder_t *one = bson_array_builder_new();
    if (!one) return false;
    if (array) {
        if (bson_array_builder_append_array_builder_begin(one, &items)) {
            int accepted = write(user, items);
            ok = bson_array_builder_append_array_builder_end(one, items) && accepted == 1;
        }
    } else if (bson_array_builder_append_document_begin(one, &child)) {
        int accepted = write(user, &child);
        ok = bson_array_builder_append_document_end(one, &child) && accepted == 1;
    }

    if (ok) ok = publish_array_element(builder, one);
    bson_array_builder_destroy(one);
    return ok;
}

API bson_t *xl_bson_array_take(bson_array_builder_t *builder)
{
    // build steals the current storage into a caller-provided bson_t and
    // resets the builder. The xlang document needs a separately owned handle.
    bson_t array;
    if (!bson_array_builder_build(builder, &array)) return NULL;
    bson_t *copy = bson_copy(&array);
    bson_destroy(&array);
    return copy;
}

// A field index owns one immutable wire image. Store only offsets and key
// lengths learned by walking it, never offsets supplied by a caller.
typedef struct {
    uint32_t offset, key_size;
} XlBsonSlot;

typedef struct {
    uint32_t count, length;
    char decimal[BSON_DECIMAL128_STRING];
    XlBsonSlot slots[];
} XlBsonIndex;

static uint8_t *index_wire(XlBsonIndex *index)
{
    return (uint8_t *)index + sizeof(*index) + index->count * sizeof(XlBsonSlot);
}

// 1 = success, 0 = invalid top level, -1 = allocation, -2 = field limit.
API int xl_bson_index_new(const bson_t *source, int64_t limit, void **out)
{
    if (!out) return 0;
    *out = NULL;
    if (!source || source->len < 5 || source->len > INT_MAX || limit < 0) return 0;
    bson_iter_t it;
    if (!bson_iter_init(&it, source)) return 0;
    uint32_t count = 0, end = 4;
    while (bson_iter_next(&it)) {
        if (count >= limit) return -2;
        ++count;
        end = it.next_off;
    }
    // A failed iterator advance can also mean truncation or an early EOD.
    const uint8_t *bytes = bson_get_data(source);
    if (end != source->len - 1 || bytes[end]) return 0;
    if (count > (SIZE_MAX - sizeof(XlBsonIndex) - source->len) / sizeof(XlBsonSlot)) return -1;
    XlBsonIndex *index = calloc(1, sizeof(*index) + count * sizeof(XlBsonSlot) + source->len);
    if (!index) return -1;
    index->count = count;
    index->length = source->len;
    uint8_t *wire = index_wire(index);
    memcpy(wire, bytes, source->len);
    if (!bson_iter_init_from_data(&it, wire, index->length)) goto fail;
    for (uint32_t i = 0; i < count; ++i) {
        if (!bson_iter_next(&it)) goto fail;
        index->slots[i] = (XlBsonSlot){bson_iter_offset(&it), bson_iter_key_len(&it)};
    }
    if (it.next_off != index->length - 1) goto fail;
    *out = index;
    return 1;
fail:
    free(index);
    return 0;
}

API void xl_bson_index_close(void *handle) { free(handle); }

API int64_t xl_bson_index_count(void *handle)
{
    return handle ? ((XlBsonIndex *)handle)->count : 0;
}

// Only positioned iterators reach the inline accessors. The native type
// check is independent of the ValueError checks on the xlang side.
static bson_type_t index_seek(void *handle, int64_t position, bson_iter_t *it)
{
    XlBsonIndex *index = handle;
    if (!index || position < 0 || position >= index->count) return BSON_TYPE_EOD;
    XlBsonSlot slot = index->slots[position];
    if (!bson_iter_init_from_data_at_offset(it, index_wire(index), index->length,
                                             slot.offset, slot.key_size)) return BSON_TYPE_EOD;
    return bson_iter_type_unsafe(it);
}

API unsigned int xl_bson_index_kind(void *handle, int64_t position)
{
    bson_iter_t it;
    return index_seek(handle, position, &it);
}

API const char *xl_bson_index_key(void *handle, int64_t position)
{
    bson_iter_t it;
    return index_seek(handle, position, &it) ? bson_iter_key_unsafe(&it) : NULL;
}

API int64_t xl_bson_index_find(void *handle, const char *key, int64_t start)
{
    XlBsonIndex *index = handle;
    if (!index || !key || start < 0) return -1;
    size_t length = strlen(key);
    const uint8_t *wire = index_wire(index);
    for (int64_t i = start; i < index->count; ++i) {
        XlBsonSlot slot = index->slots[i];
        if (length == slot.key_size && !memcmp(wire + slot.offset + 1, key, length)) return i;
    }
    return -1;
}

API int64_t xl_bson_index_integer(void *handle, int64_t position)
{
    bson_iter_t it;
    switch (index_seek(handle, position, &it)) {
    case BSON_TYPE_INT32: return bson_iter_int32_unsafe(&it);
    case BSON_TYPE_INT64: return bson_iter_int64_unsafe(&it);
    default: return 0;
    }
}

API double xl_bson_index_double(void *handle, int64_t position)
{
    bson_iter_t it;
    return index_seek(handle, position, &it) == BSON_TYPE_DOUBLE ? bson_iter_double_unsafe(&it) : 0;
}

API bool xl_bson_index_bool(void *handle, int64_t position)
{
    bson_iter_t it;
    return index_seek(handle, position, &it) == BSON_TYPE_BOOL && bson_iter_bool_unsafe(&it);
}

API int64_t xl_bson_index_date(void *handle, int64_t position)
{
    bson_iter_t it;
    return index_seek(handle, position, &it) == BSON_TYPE_DATE_TIME ? bson_iter_int64_unsafe(&it) : 0;
}

API void xl_bson_index_parts(void *handle, int64_t position, int64_t *seconds, int64_t *micros)
{
    bson_iter_t it;
    *seconds = *micros = 0;
    if (index_seek(handle, position, &it) != BSON_TYPE_DATE_TIME) return;
    *seconds = (int64_t)bson_iter_time_t_unsafe(&it);
    // The Windows SDK's timeval uses 32-bit long even on x64.
    if (*seconds < LONG_MIN || *seconds > LONG_MAX) {
        *micros = (bson_iter_int64_unsafe(&it) % 1000) * 1000;
        return;
    }
    struct timeval tv;
    bson_iter_timeval_unsafe(&it, &tv);
    *micros = tv.tv_usec;
}

API int64_t xl_bson_index_utf8_size(void *handle, int64_t position)
{
    bson_iter_t it;
    if (index_seek(handle, position, &it) != BSON_TYPE_UTF8) return -1;
    return bson_iter_utf8_len_unsafe(&it);
}

API xstrview xl_bson_index_text(void *handle, int64_t position)
{
    bson_iter_t it;
    size_t size;
    uint32_t length;
    const char *text;
    switch (index_seek(handle, position, &it)) {
    case BSON_TYPE_UTF8:
        text = bson_iter_utf8_unsafe(&it, &size);
        return (xstrview){text, size};
    case BSON_TYPE_CODE:
        text = bson_iter_code_unsafe(&it, &length);
        return (xstrview){text, length};
    default: return (xstrview){0};
    }
}

API xbytesview xl_bson_index_oid(void *handle, int64_t position)
{
    bson_iter_t it;
    if (index_seek(handle, position, &it) != BSON_TYPE_OID) return (xbytesview){0};
    return (xbytesview){bson_iter_oid_unsafe(&it)->bytes, 12};
}

API const char *xl_bson_index_decimal(void *handle, int64_t position)
{
    bson_iter_t it;
    if (index_seek(handle, position, &it) != BSON_TYPE_DECIMAL128) return NULL;
    bson_decimal128_t value;
    bson_iter_decimal128_unsafe(&it, &value);
    char *text = ((XlBsonIndex *)handle)->decimal;
    bson_decimal128_to_string(&value, text);
    return text;
}

/* A snapshot allows independent iteration after a document is mutated or
 * released. The first member has the exact address required by bson_iter_*. */
typedef struct {
    bson_iter_t iterator;
    bson_t *snapshot;
    char text[BSON_DECIMAL128_STRING];
} Fields;

API bson_iter_t *xl_bson_fields(const bson_t *doc)
{
    Fields *fields = BSON_ALIGNED_ALLOC0(Fields);
    fields->snapshot = bson_copy(doc);
    if (!bson_iter_init(&fields->iterator, fields->snapshot)) {
        xl_bson_fields_destroy(&fields->iterator);
        return NULL;
    }
    return &fields->iterator;
}

// Called on a fresh, owned Fields cursor. Never cast a visitor's borrowed
// bson_iter_t to Fields. All subsequent searches advance from this hit.
API bool xl_bson_fields_first_case(bson_iter_t *iter, const char *key)
{
    if (!iter || !key) return false;
    return bson_iter_init_find_case(iter, ((Fields *)iter)->snapshot, key);
}

API int xl_bson_find_span(bson_iter_t *iter, xbytesview buffer, int64_t offset, int64_t length)
{
    const char *key;
    int size = text_span(buffer, offset, length, &key);
    if (size < 0) return -1;
    return iter && bson_iter_find_w_len(iter, key, size) ? 1 : 0;
}

API void xl_bson_dup_utf8(const bson_iter_t *iter, void **data, unsigned int *length)
{
    if (data) *data = NULL;
    if (length) *length = 0;
    if (iter && data && length) *data = bson_iter_dup_utf8(iter, length);
}

API void xl_bson_fields_destroy(bson_iter_t *iter)
{
    if (!iter) return;
    Fields *fields = (Fields *)iter;
    bson_destroy(fields->snapshot);
    bson_free(fields);
}

typedef struct {
    XlBsonVisitor visit;
    void *user;
    int stopped;
} VisitState;

/* The driver calls visit_after once it has decoded the entire element.
 * The cursor is a private snapshot so closing the input during a callback
 * does not invalidate the iterator or the driver's key pointer. */
static bool BSON_CALL visit_field(const bson_iter_t *iter, const char *key, void *data)
{
    VisitState *state = data;
    (void)key;
    state->stopped = state->visit(state->user, (void *)iter);
    return state->stopped != 0;
}

API int xl_bson_visit(const bson_t *doc, XlBsonVisitor visit, void *user)
{
    if (!doc || !visit) return -1;
    bson_iter_t *iter = xl_bson_fields(doc);
    if (!iter) return -1;
    bson_visitor_t visitor = {0};
    visitor.visit_after = visit_field;
    VisitState state = {visit, user, 0};
    bool stopped = bson_iter_visit_all(iter, &visitor, &state);
    // Invalid UTF-8 can stop visit_all before visit_corrupt is reached.
    bool failed = iter->err_off || state.stopped < 0 || (stopped && !state.stopped);
    xl_bson_fields_destroy(iter);
    return failed ? -1 : (stopped ? 1 : 0);
}

/* Read the owned root even after a nested search or end-of-iteration. */
API xbytesview xl_bson_fields_wire(const bson_iter_t *iter)
{
    return xl_bson_wire(((const Fields *)iter)->snapshot);
}

/* The driver exposes a writable span only for the existing binary subtype.
 * Validate the entire replacement before changing any bytes. */
API bool xl_bson_overwrite_binary(bson_iter_t *iter, unsigned int subtype, xbytesview bytes)
{
    if (subtype > UINT8_MAX || bytes.Size > UINT32_MAX || (!bytes.Data && bytes.Size)) return false;
    uint32_t length = 0;
    uint8_t *target = NULL;
    bson_iter_overwrite_binary(iter, (bson_subtype_t)subtype, &length, &target);
    if (!target || length != bytes.Size) return false;
    if (length) memmove(target, bytes.Data, length);
    return true;
}

API bool xl_bson_overwrite_oid(bson_iter_t *iter, const char *value)
{
    bson_oid_t oid;
    if (!BSON_ITER_HOLDS_OID(iter) || !bson_oid_is_valid(value, strlen(value))) return false;
    bson_oid_init_from_string(&oid, value);
    bson_iter_overwrite_oid(iter, &oid);
    return true;
}

API bool xl_bson_overwrite_decimal(bson_iter_t *iter, const char *value)
{
    bson_decimal128_t decimal;
    if (!BSON_ITER_HOLDS_DECIMAL128(iter) || !bson_decimal128_from_string(value, &decimal)) return false;
    bson_iter_overwrite_decimal128(iter, &decimal);
    return true;
}

/* Only the leading iterator changes when descending. Its raw bytes still
 * belong to the original snapshot, including a nested array or document. */
API bool xl_bson_descend(bson_iter_t *iter, const char *path)
{
    bson_iter_t nested;
    if (!bson_iter_find_descendant(iter, path, &nested)) return false;
    *iter = nested;
    return true;
}

/* Copy the active container, not the top-level document. Never accept a
 * caller-provided offset or key length when resuming an iterator. */
API bson_iter_t *xl_bson_branch(bson_iter_t *iter, bool children)
{
    bson_iter_t child;
    if (children) {
        if (!bson_iter_recurse(iter, &child)) return NULL;
        iter = &child;
    }
    bson_t *snapshot = bson_new_from_data(iter->raw, iter->len);
    if (!snapshot) return NULL;
    Fields *copy = BSON_ALIGNED_ALLOC0(Fields);
    copy->snapshot = snapshot;
    bool ok = children ? bson_iter_init(&copy->iterator, snapshot) :
        bson_iter_init_from_data_at_offset(&copy->iterator, bson_get_data(snapshot), snapshot->len,
                                           bson_iter_offset(iter), bson_iter_key_len(iter));
    if (!ok) {
        xl_bson_fields_destroy(&copy->iterator);
        return NULL;
    }
    return &copy->iterator;
}

API unsigned int xl_bson_type(const bson_iter_t *iter) { return bson_iter_type(iter); }

API xstrview xl_bson_text(const bson_iter_t *iter)
{
    uint32_t size = 0;
    const char *text = bson_iter_utf8(iter, &size);
    return (xstrview){text, size};
}

API xstrview xl_bson_code(const bson_iter_t *iter)
{
    uint32_t size = 0, scope_len;
    const uint8_t *scope;
    const char *text = BSON_ITER_HOLDS_CODE(iter) ? bson_iter_code(iter, &size) :
                                                   bson_iter_codewscope(iter, &size, &scope_len, &scope);
    return (xstrview){text, size};
}

API xstrview xl_bson_symbol(const bson_iter_t *iter)
{
    uint32_t size = 0;
    const char *text = bson_iter_symbol(iter, &size);
    return (xstrview){text, size};
}

API xstrview xl_bson_collection(const bson_iter_t *iter)
{
    uint32_t size = 0;
    const char *name;
    bson_iter_dbpointer(iter, &size, &name, NULL);
    return (xstrview){name, size};
}

API const char *xl_bson_reference(bson_iter_t *iter)
{
    const bson_oid_t *id;
    bson_iter_dbpointer(iter, NULL, NULL, &id);
    char *text = ((Fields *)iter)->text;
    bson_oid_to_string(id, text);
    return text;
}

API xbytesview xl_bson_binary(const bson_iter_t *iter)
{
    uint32_t size = 0;
    const uint8_t *data = NULL;
    bson_iter_binary(iter, NULL, &size, &data);
    return (xbytesview){data, size};
}

API int xl_bson_as_int64(const bson_iter_t *iter, int64_t *result)
{
    *result = 0;
    if (BSON_ITER_HOLDS_DOUBLE(iter)) {
        // libbson uses a C cast. Reject NaN, infinity and unrepresentable
        // doubles before conversion. INT64_MAX rounds up as a double.
        double value = bson_iter_double(iter);
        if (!(value >= -0x1p63 && value < 0x1p63)) return 0;
    }
    *result = bson_iter_as_int64(iter);
    return 1;
}

API unsigned int xl_bson_subtype(const bson_iter_t *iter)
{
    return (unsigned int)bson_iter_binary_subtype(iter);
}

API const char *xl_bson_decimal(bson_iter_t *iter)
{
    bson_decimal128_t decimal;
    if (!bson_iter_decimal128(iter, &decimal)) return NULL;
    char *text = ((Fields *)iter)->text;
    bson_decimal128_to_string(&decimal, text);
    return text;
}

API const char *xl_bson_oid(bson_iter_t *iter)
{
    char *text = ((Fields *)iter)->text;
    bson_oid_to_string(bson_iter_oid(iter), text);
    return text;
}

API const char *xl_bson_regex(const bson_iter_t *iter) { return bson_iter_regex(iter, NULL); }

API const char *xl_bson_regex_options(const bson_iter_t *iter)
{
    const char *options;
    bson_iter_regex(iter, &options);
    return options;
}

API xbytesview xl_bson_nested(const bson_iter_t *iter)
{
    uint32_t size = 0;
    const uint8_t *data = NULL;
    if (BSON_ITER_HOLDS_DOCUMENT(iter)) bson_iter_document(iter, &size, &data);
    else if (BSON_ITER_HOLDS_ARRAY(iter)) bson_iter_array(iter, &size, &data);
    else if (BSON_ITER_HOLDS_CODEWSCOPE(iter)) bson_iter_codewscope(iter, NULL, &size, &data);
    return (xbytesview){data, size};
}

API bool xl_bson_append_field(bson_t *doc, const char *key, bson_iter_t *iter)
{
    return bson_append_iter(doc, key, -1, iter);
}
