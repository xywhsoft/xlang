// Link to the staged bridge and the pinned libbson. Exercise all wire types
// without a server. No xlang object or callback owns an SDK iterator here.
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <bson/bson.h>
#include "../include/mongodb_binding_abi.h"

static void all_types(void)
{
    bson_oid_t id;
    bson_oid_init_from_string(&id, "65ea7d19b8351290e47532f3");
    bson_decimal128_t decimal;
    assert(bson_decimal128_from_string("1234.5600", &decimal));
    bson_t array = BSON_INITIALIZER;
    BSON_APPEND_INT32(&array, "0", -1);
    bson_t item = BSON_INITIALIZER;
    BSON_APPEND_INT32(&item, "count", 15);
    bson_t doc = BSON_INITIALIZER;
    BSON_APPEND_DOUBLE(&doc, "weight", -0.0);
    BSON_APPEND_UTF8(&doc, "route", "B12");
    assert(bson_append_utf8(&doc, "tag", -1, "A\0B", 3));
    BSON_APPEND_DOCUMENT(&doc, "item", &item);
    BSON_APPEND_ARRAY(&doc, "rows", &array);
    const uint8_t raw[] = {0, 240, 0};
    BSON_APPEND_BINARY(&doc, "raw", BSON_SUBTYPE_USER, raw, sizeof raw);
    BSON_APPEND_BINARY(&doc, "legacy", BSON_SUBTYPE_BINARY_DEPRECATED, raw, sizeof raw);
    BSON_APPEND_BINARY(&doc, "empty", BSON_SUBTYPE_BINARY, raw, 0);
    BSON_APPEND_UNDEFINED(&doc, "unused");
    BSON_APPEND_OID(&doc, "id", &id);
    BSON_APPEND_BOOL(&doc, "paid", false);
    BSON_APPEND_DATE_TIME(&doc, "due", INT64_C(-9007199254740993));
    BSON_APPEND_NULL(&doc, "nil");
    BSON_APPEND_REGEX(&doc, "format", "abc", "is");
    BSON_APPEND_DBPOINTER(&doc, "ref", "rows", &id);
    BSON_APPEND_CODE(&doc, "code", "return true;");
    assert(bson_append_symbol(&doc, "symbol", -1, "A\0B", 3));
    BSON_APPEND_CODE_WITH_SCOPE(&doc, "scoped", "return count;", &item);
    BSON_APPEND_INT32(&doc, "min", INT32_MIN);
    BSON_APPEND_TIMESTAMP(&doc, "time", UINT32_MAX, 0x80000000u);
    BSON_APPEND_INT64(&doc, "max", INT64_MAX);
    BSON_APPEND_DECIMAL128(&doc, "unit", &decimal);
    BSON_APPEND_MAXKEY(&doc, "upper");
    BSON_APPEND_MINKEY(&doc, "lower");
    BSON_APPEND_NULL(&doc, "");
    BSON_APPEND_DOCUMENT(&doc, "{section", &item);
    BSON_APPEND_UTF8(&doc, "]suffix", "data");
    assert(bson_count_keys(&doc) == 27);

    for (int repeat = 0; repeat < 32; ++repeat) {
        void *p = xl_bson_projection_new(&doc, (int)doc.len);
        bson_iter_t iter;
        assert(p && bson_iter_init(&iter, &doc));
        while (bson_iter_next(&iter)) {
            const char *key = bson_iter_key(&iter);
            bson_type_t kind = bson_iter_type(&iter);
            assert(xl_bson_projection_matches(p, key, kind));
            assert(xl_bson_projection_copy(p, key, key, kind) == 1);
        }
        assert(xl_bson_projection_copy(p, "nil", "", 0) == -1);
        bson_t result = BSON_INITIALIZER;
        assert(xl_bson_projection_snapshot(p, &result) == 1);
        xl_bson_projection_destroy(p);
        assert(bson_equal(&doc, &result));
        bson_destroy(&result);
    }
    bson_destroy(&doc);
    bson_destroy(&array);
    bson_destroy(&item);
}

// Mix the checked lookup and the void pop across calls. In the 2.5.10
// headers BCON_EXTRACT_CTX calls the wrong function, even for a simple pop.
static void continuation(void)
{
    bson_t *input = BCON_NEW("row", "{", "n", BCON_INT32(18), "}", "n", BCON_INT32(5));
    void *p = xl_bson_projection_new(input, 4096);
    bson_destroy(input);
    for (int pass = 0; pass < 32; ++pass) {
        assert(xl_bson_projection_enter(p, "row") == 1);
        assert(xl_bson_projection_enter(p, "n") == 0);
        assert(xl_bson_projection_copy(p, "n", "child", BSON_TYPE_INT32) == 1);
        assert(xl_bson_projection_leave(p) == 1);
        assert(xl_bson_projection_copy(p, "n", "parent", BSON_TYPE_INT32) == 1);
    }
    bson_t result = BSON_INITIALIZER;
    assert(xl_bson_projection_snapshot(p, &result) == 1);
    xl_bson_projection_destroy(p);
    bson_iter_t it;
    assert(bson_iter_init(&it, &result));
    for (int pass = 0; pass < 32; ++pass) {
        assert(bson_iter_next(&it) && bson_iter_int32(&it) == 18);
        assert(bson_iter_next(&it) && bson_iter_int32(&it) == 5);
    }
    assert(!bson_iter_next(&it));
    bson_destroy(&result);
}

static void nested(void)
{
    bson_t item = BSON_INITIALIZER;
    BSON_APPEND_BOOL(&item, "[ready", true);
    bson_t source = BSON_INITIALIZER;
    BSON_APPEND_DOCUMENT(&source, "{item", &item);
    for (int pass = 0; pass < 64; ++pass) {
        void *p = xl_bson_projection_new(&source, 16384);
        assert(p);
        assert(xl_bson_projection_enter(p, "{item") == 1);
        assert(xl_bson_projection_matches(p, "[ready", BSON_TYPE_BOOL));
        assert(xl_bson_projection_enter(p, "[ready") == 0);
        assert(xl_bson_projection_enter(p, "missing") == 0);
        for (int i = 1; i < BCON_STACK_MAX; ++i)
            assert(xl_bson_projection_begin(p, "}") == 1);
        assert(xl_bson_projection_begin(p, "x") == -1);
        for (int i = 0; i < 32; ++i) {
            assert(xl_bson_projection_copy(p, "[ready", "{status", 0) == 1);
            assert(xl_bson_projection_append(p, &item) == 1);
        }
        bson_t out = BSON_INITIALIZER;
        assert(xl_bson_projection_snapshot(p, &out) == -2 && out.len == 5);
        if (pass & 1) {
            for (int i = 1; i < BCON_STACK_MAX; ++i)
                assert(xl_bson_projection_end(p) == 1);
            assert(xl_bson_projection_end(p) == -2);
            assert(xl_bson_projection_snapshot(p, &out) == -2);
            assert(xl_bson_projection_leave(p) == 1);
            assert(xl_bson_projection_leave(p) == -2);
            assert(xl_bson_projection_snapshot(p, &out) == 1);
            assert(out.len == 5 + (BCON_STACK_MAX - 1) * 8 + 32 * (10 + 9));
            assert(bson_validate(&out, BSON_VALIDATE_NONE, NULL));
        }
        xl_bson_projection_destroy(p);
        bson_destroy(&out);
    }
    bson_destroy(&source);
    bson_destroy(&item);
}

int main(void)
{
    all_types();
    continuation();
    nested();
    puts("MongoDB projection wire types and context cleanup ok");
    return 0;
}
