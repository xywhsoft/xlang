/* Check the unchecked SDK accessors only on well-formed, correctly typed data.
 * These calls belong in the test process, never in exported xlang functions. */
#include <assert.h>
#include <bson/bson.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#ifdef NDEBUG
#error This fixture requires active assertions
#endif

static unsigned fields;
static unsigned documents;
static unsigned pairs;

static void select_field(const bson_t *doc, bson_iter_t *it, const char *key, bson_type_t type)
{
    assert(bson_iter_init_find(it, doc, key));
    assert(bson_iter_type(it) == type && bson_iter_type_unsafe(it) == type);
    const char *name = bson_iter_key(it);
    assert(name == bson_iter_key_unsafe(it) && !strcmp(name, key));
    assert(bson_iter_key_len(it) == strlen(key));
    ++fields;
}

static int sign_of(int n)
{
    return (n > 0) - (n < 0);
}

static bson_oid_t check_oid(const char *hex)
{
    bson_oid_t id, raw, copy, copy_raw;
    assert(strlen(hex) == 24 && bson_oid_is_valid(hex, 24));
    bson_oid_init_from_string(&id, hex);
    bson_oid_init_from_string_unsafe(&raw, hex);
    assert(!memcmp(id.bytes, raw.bytes, sizeof(id.bytes)));
    bson_oid_copy(&id, &copy);
    bson_oid_copy_unsafe(&raw, &copy_raw);
    assert(!memcmp(id.bytes, copy.bytes, sizeof(id.bytes)));
    assert(!memcmp(id.bytes, copy_raw.bytes, sizeof(id.bytes)));
    assert(bson_oid_hash(&id) == bson_oid_hash_unsafe(&raw));
    time_t created = bson_oid_get_time_t(&id);
    assert(created == bson_oid_get_time_t_unsafe(&raw));
    uint32_t seconds = 0;
    for (int i = 0; i < 4; ++i) seconds = (seconds << 8) | id.bytes[i];
    assert((uint64_t)created == seconds);
    return id;
}

static void compare_oid(const bson_oid_t *a, const bson_oid_t *b)
{
    int expected = sign_of(memcmp(a->bytes, b->bytes, sizeof(a->bytes)));
    int checked = bson_oid_compare(a, b);
    assert(sign_of(checked) == expected && checked == bson_oid_compare_unsafe(a, b));
    assert(bson_oid_equal(a, b) == (expected == 0));
    assert(bson_oid_equal_unsafe(a, b) == (expected == 0));
    ++pairs;
}

static void sample(const bson_oid_t *id, int32_t small, int64_t large, double number,
                   int64_t ms, const char *decimal, bool flag, const char *text, int size)
{
    bson_decimal128_t original, checked, raw;
    assert(bson_decimal128_from_string(decimal, &original));
    bson_t doc = BSON_INITIALIZER;
    assert(BSON_APPEND_OID(&doc, "_id", id));
    assert(BSON_APPEND_INT32(&doc, "small", small));
    assert(BSON_APPEND_INT64(&doc, "large", large));
    assert(BSON_APPEND_BOOL(&doc, "flag", flag));
    assert(BSON_APPEND_DECIMAL128(&doc, "price", &original));
    assert(BSON_APPEND_DOUBLE(&doc, "weight", number));
    assert(BSON_APPEND_DATE_TIME(&doc, "time", ms));
    assert(BSON_APPEND_CODE(&doc, "rule", flag ? "return 42;" : ""));
    const char *tag = "\xe7\xae\xb1";
    assert(bson_append_utf8(&doc, tag, -1, text, size));
    assert(bson_validate(&doc, BSON_VALIDATE_UTF8 | BSON_VALIDATE_UTF8_ALLOW_NULL, NULL));

    bson_iter_t it;
    select_field(&doc, &it, "_id", BSON_TYPE_OID);
    const bson_oid_t *borrow = bson_iter_oid(&it);
    assert(borrow == bson_iter_oid_unsafe(&it) && bson_oid_equal(borrow, id));
    select_field(&doc, &it, "small", BSON_TYPE_INT32);
    assert(bson_iter_int32(&it) == small && bson_iter_int32_unsafe(&it) == small);
    select_field(&doc, &it, "large", BSON_TYPE_INT64);
    assert(bson_iter_int64(&it) == large && bson_iter_int64_unsafe(&it) == large);
    select_field(&doc, &it, "flag", BSON_TYPE_BOOL);
    assert(bson_iter_bool(&it) == flag && bson_iter_bool_unsafe(&it) == flag);
    select_field(&doc, &it, "price", BSON_TYPE_DECIMAL128);
    assert(bson_iter_decimal128(&it, &checked));
    bson_iter_decimal128_unsafe(&it, &raw);
    assert(checked.high == raw.high && checked.low == raw.low);
    assert(original.high == raw.high && original.low == raw.low);
    select_field(&doc, &it, "weight", BSON_TYPE_DOUBLE);
    double d = bson_iter_double(&it), u = bson_iter_double_unsafe(&it);
    assert(!memcmp(&d, &u, sizeof(d)) && !memcmp(&d, &number, sizeof(d)));
    select_field(&doc, &it, "time", BSON_TYPE_DATE_TIME);
    assert(bson_iter_time_t(&it) == bson_iter_time_t_unsafe(&it));
    assert((int64_t)bson_iter_time_t(&it) == ms / 1000);
    struct timeval tv, tv_raw;
    bson_iter_timeval(&it, &tv);
    bson_iter_timeval_unsafe(&it, &tv_raw);
    assert(tv.tv_sec == tv_raw.tv_sec && tv.tv_usec == tv_raw.tv_usec);
    assert(tv.tv_sec == ms / 1000 && tv.tv_usec == ms % 1000 * 1000);
    select_field(&doc, &it, "rule", BSON_TYPE_CODE);
    uint32_t n, nraw;
    const char *code = bson_iter_code(&it, &n);
    assert(code == bson_iter_code_unsafe(&it, &nraw));
    assert(n == nraw && n == bson_iter_utf8_len_unsafe(&it) && n == (flag ? 10u : 0u));
    assert(!strcmp(code, flag ? "return 42;" : ""));
    select_field(&doc, &it, tag, BSON_TYPE_UTF8);
    size_t length;
    const char *value = bson_iter_utf8(&it, &n);
    assert(value == bson_iter_utf8_unsafe(&it, &length));
    assert(n == length && n == bson_iter_utf8_len_unsafe(&it) && n == (uint32_t)size);
    assert(!memcmp(value, text, length) && value[length] == 0);
    /* The untyped forms are never called on mismatches. */
    assert(!bson_iter_oid(&it));
    assert(!bson_iter_code(&it, &n) && n == 0);
    bson_destroy(&doc);
    ++documents;
}

int main(void)
{
    static const char *const ids[] = {
        "000000000000000000000000", "000000000000000000000001",
        "7fffffff01020304abcdef00", "8000000001020304ABCDEF00",
        "8000000001020304abcdef00", "FFFFFFFFFFFFFFFFFFFFFFFF"
    };
    static const char *const decimals[] = {"0", "-0.00", "1E-6176", "9.999999999999999999999999999999999E6144", "NaN", "-Infinity"};
    static const int32_t small[] = {INT32_MIN, -1, 0, 1, INT32_MAX};
    static const int64_t large[] = {INT64_MIN, -9007199254740993LL, 0, 9007199254740993LL, INT64_MAX};
    static const double numbers[] = {-0.0, 0.0, 0.125, -7.25, INFINITY, -INFINITY, NAN};
    static const int64_t times[] = {-2147483648000LL, -1001, -999, -1, 0, 1, 999, 1001, 2147483647999LL};
    static const char label[] = "\xe7\xae\xb1\0A\xf0\x9f\x93\xa6";
    bson_oid_t oid[6];
    for (int i = 0; i < 6; ++i) oid[i] = check_oid(ids[i]);
    for (int i = 0; i < 6; ++i)
        for (int j = 0; j < 6; ++j) compare_oid(&oid[i], &oid[j]);
    for (int i = 0; i < 630; ++i)
        sample(&oid[i % 6], small[i % 5], large[(i / 5) % 5], numbers[i % 7], times[i % 9],
               decimals[(i / 9) % 6], i % 2 != 0, label, i % 3 == 0 ? 0 : i % 3 == 1 ? 3 : (int)sizeof(label) - 1);
    assert(documents == 630 && fields == 5670 && pairs == 36);
    printf("BSON accessors ok: %u documents, %u fields, %u ObjectId pairs\n", documents, fields, pairs);
    return 0;
}
