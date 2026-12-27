// White-box test for the pinned libbson implementation. Build from the repo
// root with GCC, substituting the SDK include root and runtime include path.
// gcc -std=c11 -O2 -fwhole-program -Ilib/bindings/mongodb/native
//     -I<sdk>/bson-2.5.10 -I<sdk>/mongoc-2.5.10 -I<runtime-include>
//     tools/test_mongodb_batch_ownership.c <path-to-libbson2> -o ownership
// Put the matching library on the runtime search path before running it.
#ifdef NDEBUG
#error Batch ownership checks require assertions
#endif
#include <assert.h>
#include "mongodb_operations.c"

static void exercise_batch(void)
{
    DocumentBatch *batch = xl_bson_batch_new(41);
    assert(batch && xl_bson_batch_count(batch) == 0);

    /* A read-only view cannot be stolen, and refusal must leave it usable. */
    static const uint8_t empty[] = {5, 0, 0, 0, 0};
    bson_t view;
    assert(bson_init_static(&view, empty, sizeof(empty)));
    assert(xl_bson_batch_append(batch, &view, true) == -1);
    assert(!xl_bson_batch_count(batch) && bson_get_data(&view) == empty);
    assert(xl_bson_batch_append(batch, &view, false) == 1);
    bson_destroy(&view);
    assert(bson_empty(batch->items[0]));

    uint8_t bytes[1024] = {0};
    const uint8_t *originals[20];
    for (size_t i = 0; i < 20; i++) {
        bson_t *doc = bson_new();
        bytes[0] = (uint8_t)i;
        assert(BSON_APPEND_BINARY(doc, "payload", BSON_SUBTYPE_BINARY, bytes, sizeof(bytes)));
        originals[i] = bson_get_data(doc);
        assert(xl_bson_batch_append(batch, doc, false) == 1);
        assert(bson_get_data(batch->items[1 + i * 2]) != originals[i]);
        assert(xl_bson_batch_append(batch, doc, true) == 1);
        /* doc has been consumed. Never dereference or free it again. */
    }
    assert(xl_bson_batch_count(batch) == 41);
    for (size_t i = 0; i < 20; i++) {
        const bson_t *copy = batch->items[1 + i * 2];
        const bson_t *moved = batch->items[2 + i * 2];
        assert(bson_get_data(moved) == originals[i]);
        assert(bson_equal(copy, moved));
    }
    bson_t *small = bson_new();
    assert(BSON_APPEND_INT32(small, "n", 1));
    assert(xl_bson_batch_append(batch, small, true) == 0);
    assert(bson_has_field(small, "n"));
    xl_bson_batch_clear(batch);
    assert(xl_bson_batch_append(batch, small, true) == 1);
    assert(bson_has_field(batch->items[0], "n"));
    xl_bson_batch_destroy(batch);
}

int main(void)
{
    assert(!xl_bson_batch_new(0));
    for (int i = 0; i < 64; i++) exercise_batch();
    puts("BSON batch native copy and move ownership ok");
    return 0;
}
