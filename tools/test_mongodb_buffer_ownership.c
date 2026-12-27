// Test the private buffer against the same SDK's ordinary BSON append path.
// gcc -std=c11 -O2 -fwhole-program -Ilib/bindings/mongodb/native
//     -I<sdk>/bson-2.5.10 -I<sdk>/mongoc-2.5.10 -I<runtime-include>
//     tools/test_mongodb_buffer_ownership.c <path-to-libbson2> -o buffer_test
// Put the matching libbson on the runtime search path before running it.
#ifdef NDEBUG
#error Buffer ownership checks require assertions
#endif
#include <assert.h>
#include <stdlib.h>

static int fail_after;

static void *allocate(size_t n, size_t width)
{
    if (fail_after && !--fail_after) return NULL;
    return calloc(n, width);
}

#define calloc allocate
#include "mongodb_bson.c"
#undef calloc

static void check_size(unsigned length)
{
    uint8_t payload[1024];
    for (unsigned i = 0; i < length; ++i) payload[i] = (uint8_t)(37 * i + length);
    bson_t head = BSON_INITIALIZER, fields = BSON_INITIALIZER;
    assert(BSON_APPEND_INT32(&head, "size", (int32_t)length));
    assert(BSON_APPEND_BINARY(&fields, "data", BSON_SUBTYPE_BINARY, payload, length));
    bson_t source = BSON_INITIALIZER;
    assert(BSON_APPEND_INT32(&source, "size", (int32_t)length));
    assert(BSON_APPEND_BINARY(&source, "data", BSON_SUBTYPE_BINARY, payload, length));

    MongoBsonStorage *storage = xl_bson_storage_new((int)source.len - 1);
    assert(storage && xl_bson_storage_append(storage, &head));
    assert(xl_bson_storage_required(storage, &fields) == source.len);
    assert(!xl_bson_storage_append(storage, &fields));
    assert(bson_equal(storage->document, &head));
    uint8_t *original = storage->bytes;
    fail_after = 1;
    assert(!xl_bson_storage_reserve(storage, (int)source.len));
    assert(!fail_after && original == storage->bytes && storage->capacity == source.len - 1);
    assert(bson_equal(storage->document, &head));
    assert(xl_bson_storage_reserve(storage, (int)source.len));
    assert(xl_bson_storage_append(storage, &fields));
    assert(bson_get_data(storage->document) == storage->bytes && storage->capacity == source.len);
    assert(bson_equal(storage->document, &source));

    bson_t copy = BSON_INITIALIZER;
    assert(!xl_bson_storage_copy(storage, &copy));
    xl_bson_storage_clear(storage);
    assert(xl_bson_storage_used(storage) == 5);
    assert(xl_bson_storage_append(storage, &source));
    assert(bson_equal(storage->document, &copy));
    xl_bson_storage_destroy(storage);
    assert(bson_equal(&copy, &source));
    bson_destroy(&copy);
    bson_destroy(&source);
    bson_destroy(&fields);
    bson_destroy(&head);
}

int main(void)
{
    for (int i = 1; i <= 2; ++i) {
        fail_after = i;
        assert(!xl_bson_storage_new(5) && !fail_after);
    }
    for (unsigned length = 0; length <= 1024; ++length) check_size(length);
    puts("BSON storage 1025 wire comparisons and 1027 failed allocations ok");
    return 0;
}
