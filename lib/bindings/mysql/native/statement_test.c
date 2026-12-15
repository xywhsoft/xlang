/* Build alone from the development tree. Only fail allocations in the bridge,
 * never in Connector/C, the C runtime, or the test server. */
#ifndef _WIN32
#define _GNU_SOURCE
#endif
#include <assert.h>
#include <stdlib.h>
#include <string.h>

static unsigned int fail_after;
static void *owned[64];
static size_t live;

static void *record_alloc(void *address)
{
    if (address) {
        assert(live < sizeof(owned) / sizeof(*owned));
        owned[live++] = address;
    }
    return address;
}

static void *test_malloc(size_t size)
{
    if (fail_after && !--fail_after) return NULL;
    return record_alloc(malloc(size));
}

static void *test_calloc(size_t n, size_t size)
{
    if (fail_after && !--fail_after) return NULL;
    return record_alloc(calloc(n, size));
}

static void test_free(void *address)
{
    for (size_t i = 0; i < live; ++i) {
        if (address == owned[i]) {
            owned[i] = owned[--live];
            owned[live] = NULL;
            break;
        }
    }
    free(address);
}

#define malloc test_malloc
#define calloc test_calloc
#define free test_free
#include "mysql_binding.c"
#undef malloc
#undef calloc
#undef free

static const char *setting(const char *name, const char *fallback)
{
    const char *value = getenv(name);
    return value ? value : fallback;
}

static void assert_roundtrip(void *stmt, const char *expected, size_t size)
{
    void *result = xl_mysql_statement_execute(stmt);
    assert(result && !xl_mysql_code(result) && xl_mysql_next(result));
    assert(!xl_mysql_null(result, 0) && xl_mysql_length(result, 0) == size);
    void *value = xl_mysql_copy(result, 0);
    assert(value && !memcmp(value, expected, size));
    xl_mysql_free(value);
    assert(!xl_mysql_next(result));
    xl_mysql_finish(result);
    assert(!xl_mysql_code(result));
    xl_mysql_dispose(result);
}

int main(void)
{
    const char *user = getenv("XLANG_MYSQL_USER");
    assert(user && *user);
    void *db = xl_mysql_open(setting("XLANG_MYSQL_HOST", "localhost"),
                             (unsigned int)atoi(setting("XLANG_MYSQL_PORT", "3306")), user,
                             setting("XLANG_MYSQL_PASSWORD", ""), "mysql",
                             setting("XLANG_MYSQL_SOCKET", ""), 5);
    assert(xl_mysql_ready(db));
    size_t baseline = live;
    const char sql[] = "SELECT ?";
    for (unsigned int n = 1; n <= 3; ++n) {
        fail_after = n;
        void *failed = xl_mysql_prepare(db, sql, sizeof(sql) - 1);
        assert(!fail_after && !xl_mysql_statement_ready(failed));
        if (n == 1) assert(!failed);
        else assert(failed && !strcmp(xl_mysql_state(xl_mysql_statement_status(failed)), "HY001"));
        xl_mysql_statement_close(failed);
        assert(live == baseline);
    }
    void *s = xl_mysql_prepare(db, sql, sizeof(sql) - 1);
    char payload[257];
    memset(payload, 'Q', sizeof(payload));
    payload[64] = 0;
    assert(xl_mysql_statement_ready(s) && xl_mysql_bind_bytes(s, 0, payload, sizeof(payload)));
    memset(payload, 'R', sizeof(payload));
    fail_after = 1;
    assert(!xl_mysql_bind_bytes(s, 0, payload, sizeof(payload)) && !fail_after);
    memset(payload, 'Q', sizeof(payload));
    payload[64] = 0;
    size_t retained = live;
    for (unsigned int n = 1; n <= 4; ++n) {
        fail_after = n;
        void *result = xl_mysql_statement_execute(s);
        if (n == 1) assert(!result);
        else if (n <= 3) assert(result && !strcmp(xl_mysql_state(result), "HY001"));
        else assert(result && xl_mysql_next(result) && !xl_mysql_copy(result, 0));
        assert(!fail_after);
        xl_mysql_dispose(result);
        assert_roundtrip(s, payload, sizeof(payload));
        assert(live == retained);
    }
    for (unsigned int n = 0; n < 128; ++n) {
        void *result = xl_mysql_statement_execute(s);
        assert(result && !xl_mysql_code(result));
        xl_mysql_dispose(result); /* Simulate an exception before the first fetch. */
        assert_roundtrip(s, payload, sizeof(payload));
        assert(live == retained);
    }
    void *other = xl_mysql_prepare(db, sql, sizeof(sql) - 1);
    assert(other && xl_mysql_bind_text(other, 0, "", 0));
    assert(xl_mysql_send_long_data(other, 0, "open", 4));
    xl_mysql_close(db);
    assert(!xl_mysql_statement_ready(s) && !xl_mysql_statement_ready(other));
    xl_mysql_statement_close(s);
    xl_mysql_statement_close(other);
    assert(!live);
    mysql_library_end();
    puts("MySQL bridge allocation failures and statement cleanup ok");
    return 0;
}
